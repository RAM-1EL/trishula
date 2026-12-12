// Horizon / libounce glue for aw360: what newlib lacks, crash visibility, and per-thread
// CPU accounting.
//
// - pthread_setname_np / pthread_kill: declared by newlib, missing from libounce.
// - assert() and uncaught exceptions end the program back to the menu without a word:
//   both are shown on screen and written to sdmc:/aw360/boot.txt.
// - pthread_create is wrapped (-Wl,--wrap=pthread_create): every thread records its
//   kernel handle, so the main loop can read each thread's CPU time (svcGetInfo
//   ThreadTickCount) and show the busiest ones.

#include <switch.h>

#include <algorithm>
#include <condition_variable>
#include <cstdarg>
#include <malloc.h>
#include <switch2/memory/heap.h>
#include <chrono>
#include <atomic>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <strings.h>
#include <exception>
#include <mutex>
#include <string>
#include <vector>

#include <pthread.h>
#include <sys/stat.h>

namespace {

void boot_mark(const char* what) {
  mkdir("sdmc:/aw360", 0777);
  if (FILE* f = fopen("sdmc:/aw360/boot.txt", "a")) {
    fprintf(f, "%s\n", what);
    fclose(f);
  }
}

[[noreturn]] void fatal_screen(const char* msg) {
  boot_mark(msg);
  PrintConsole* con = consoleGetDefault();
  consoleInit(con);
  printf("\n%s\n\nPress + to quit.\n", msg);
  padConfigureInput(1, HidNpadStyleSet_NpadStandard);
  PadState pad;
  padInitializeDefault(&pad);
  while (appletMainLoop()) {
    padUpdate(&pad);
    if (padGetButtonsDown(&pad) & HidNpadButton_Plus) break;
    consoleUpdate(con);
  }
  _Exit(2);
}

void on_terminate() {
  char msg[400] = "std::terminate (no exception)";
  if (auto e = std::current_exception()) {
    try {
      std::rethrow_exception(e);
    } catch (const std::exception& ex) {
      snprintf(msg, sizeof msg, "uncaught exception: %s", ex.what());
    } catch (...) {
      snprintf(msg, sizeof msg, "uncaught exception (not std::exception)");
    }
  }
  fatal_screen(msg);
}

__attribute__((constructor(101))) void early_start() {
  remove("sdmc:/aw360/boot.txt");
  boot_mark("global constructors start");
  std::set_terminate(on_terminate);
}

// ---- threads ---------------------------------------------------------------------------

constexpr size_t kMinStack = 4u << 20;  // ReXGlue's own default; guest code recurses deep

struct ThreadRec {
  Handle handle = 0;
  pthread_t self{};
  char name[32] = "";
  uint64_t last_ticks = 0;
  double last_pct = 0;
  uint64_t hitch_ticks = 0;  // CPU ticks at the last guest swap (hitch.txt cpu lines)
  bool alive = true;
  // The guest wait this thread is in (xobject.cpp, REX_WAIT_NOTE), for hang diagnosis.
  std::atomic<const char*> wait_what{nullptr};
  std::atomic<uint32_t> wait_lr{0};
  std::atomic<int64_t> wait_timeout_ms{0};
  std::atomic<int64_t> wait_since_ms{0};
  std::atomic<uint64_t> waits{0};
  std::atomic<uint32_t> guest_self{0};   // its guest KTHREAD, once known
  std::atomic<uint32_t> wait_object{0};  // guest address of the object waited on
  std::atomic<uint32_t> wait_lock{0};    // critical section it waits to enter, if any
  std::atomic<uint32_t> wait_owner{0};   // and the KTHREAD holding it
  std::atomic<int32_t> wait_lock_count{0}, wait_recursion{0};
  // Kernel-call breadcrumbs (hook.h, REX_HOOK): the last 8 calls, and whether one is running.
  static constexpr int kCrumbs = 8;
  std::atomic<const char*> crumb_name[kCrumbs] = {};
  std::atomic<uint32_t> crumb_lr[kCrumbs] = {};
  std::atomic<uint32_t> crumb_next{0};
  std::atomic<bool> in_call{false};
  std::atomic<uint32_t> wait_flink{0};
  int placed = 0;  // core placement (place_threads): 0 not yet, 1 shared cores, 2 a core of its own
};

thread_local ThreadRec* t_rec = nullptr;

int64_t now_ms() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(
             std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

std::mutex g_lock;
std::vector<ThreadRec*> g_threads;

struct Start {
  void* (*fn)(void*);
  void* arg;
  ThreadRec* rec;
};

void* trampoline(void* p) {
  Start s = *static_cast<Start*>(p);
  delete static_cast<Start*>(p);
  s.rec->handle = threadGetCurHandle();
  t_rec = s.rec;
  void* r = s.fn(s.arg);
  std::lock_guard<std::mutex> lock(g_lock);
  s.rec->alive = false;
  return r;
}

uint64_t thread_ticks(Handle h) {
  uint64_t ticks = 0;
  if (R_FAILED(svcGetInfo(&ticks, InfoType_ThreadTickCount, h, UINT64_MAX))) return 0;
  return ticks;
}

// ---- core placement ----------------------------------------------------------------------
// The app gets cores 0..5. The game's two heavy threads limit the frame rate: the main thread
// and its busiest worker each get a core of their own (0 and 1) and priority 45 (libounce
// starts threads at 59, lower is more urgent); everything else shares cores 2..5. ReXGlue's
// own affinity code does nothing here (pthread affinity is missing on kaiHEN). As in Vajra.
constexpr u32 kCoresShared = 0x3C;
ThreadRec* g_own_core1 = nullptr;  // the worker on core 1, under g_lock

void place(ThreadRec* r, int how) {
  static uint32_t next_shared = 0;
  Result rc;
  const bool main_thread = strncmp(r->name, "Main XThread", 12) == 0;
  if (how == 2) {
    rc = svcSetThreadCoreMask(r->handle, main_thread ? 0 : 1, main_thread ? 0x1 : 0x2);
    if (R_SUCCEEDED(rc)) rc = svcSetThreadPriority(r->handle, 45);
  } else {
    rc = svcSetThreadCoreMask(r->handle, 2 + int(next_shared++ % 4), kCoresShared);
    if (R_SUCCEEDED(rc) && r->placed == 2) rc = svcSetThreadPriority(r->handle, 59);
  }
  r->placed = how;
  if (how == 2 || R_FAILED(rc)) {
    char line[128];
    snprintf(line, sizeof line, "place %s on %s: rc 0x%x", r->name[0] ? r->name : "?",
             how == 2 ? (main_thread ? "core 0" : "core 1") : "cores 2-5", unsigned(rc));
    boot_mark(line);
  }
}

// Called with g_lock held, after a 5 s window's figures.
void place_threads() {
  ThreadRec* best = nullptr;
  for (ThreadRec* r : g_threads) {
    if (!r->alive || !r->handle) continue;
    if (strncmp(r->name, "Main XThread", 12) == 0) {
      if (r->placed != 2) place(r, 2);
      continue;
    }
    if (!r->placed) place(r, 1);
    if (r != g_own_core1 && (!best || r->last_pct > best->last_pct)) best = r;
  }
  if (g_own_core1 && !g_own_core1->alive) g_own_core1 = nullptr;
  // A worker earns core 1 above 25 %, and loses it to one 15 points busier.
  if (best && best->last_pct > 25.0 &&
      (!g_own_core1 || best->last_pct > g_own_core1->last_pct + 15.0)) {
    if (g_own_core1) place(g_own_core1, 1);
    g_own_core1 = best;
    place(best, 2);
  }
}

}  // namespace

extern "C" {

void aw360_boot_mark(const char* what) { boot_mark(what); }

[[noreturn]] void aw360_fatal(const char* msg) { fatal_screen(msg); }

int __real_pthread_create(pthread_t*, const pthread_attr_t*, void* (*)(void*), void*);

int __wrap_pthread_create(pthread_t* t, const pthread_attr_t* attr, void* (*fn)(void*), void* arg) {
  pthread_attr_t a;
  size_t size = 0;
  if (attr) {
    a = *attr;
    pthread_attr_getstacksize(&a, &size);
  } else {
    pthread_attr_init(&a);
  }
  if (size < kMinStack) pthread_attr_setstacksize(&a, kMinStack);
  auto* rec = new ThreadRec();
  {
    std::lock_guard<std::mutex> lock(g_lock);
    g_threads.push_back(rec);
  }
  int rc = __real_pthread_create(t, &a, trampoline, new Start{fn, arg, rec});
  {
    std::lock_guard<std::mutex> lock(g_lock);
    if (rc != 0) rec->alive = false;
    else rec->self = *t;  // before anyone can name it (ReXGlue names it right after)
  }
  if (!attr) pthread_attr_destroy(&a);
  return rc;
}

int pthread_setname_np(pthread_t thread, const char* name) {
  std::lock_guard<std::mutex> lock(g_lock);
  for (ThreadRec* r : g_threads) {
    if (r->alive && pthread_equal(r->self, thread)) {
      snprintf(r->name, sizeof r->name, "%s", name ? name : "");
      break;
    }
  }
  return 0;
}

int pthread_kill(pthread_t, int) { return ENOSYS; }  // Horizon has no signals

[[noreturn]] void __assert_func(const char* file, int line, const char* func, const char* expr) {
  char msg[512];
  snprintf(msg, sizeof msg, "ASSERT FAILED: %s\n  in %s\n  at %s:%d", expr, func ? func : "?", file,
           line);
  fatal_screen(msg);
}

// Busiest threads over the last window (window_s > 0 measures a new window; < 0 prints
// the last one again). The Switch 2 system counter runs at 31.25 MHz: 32 ns a tick.
void aw360_thread_report(FILE* out, double window_s) {
  std::lock_guard<std::mutex> lock(g_lock);
  if (window_s > 0) {
    for (ThreadRec* r : g_threads) {
      if (!r->alive || !r->handle) {
        r->last_pct = 0;
        continue;
      }
      uint64_t ticks = thread_ticks(r->handle);
      // A thread new this window: its whole life so far (it started inside the window).
      // A failed read (a thread on its way out) gives 0 ticks: no figure rather than a wrap.
      r->last_pct = ticks >= r->last_ticks
                        ? 100.0 * double(ticks - r->last_ticks) * 32e-9 / window_s
                        : 0;
      r->last_ticks = ticks;
    }
    place_threads();
  }
  if (!out) return;  // placement only (quiet mode)
  std::vector<ThreadRec*> busy;
  for (ThreadRec* r : g_threads)
    if (r->alive && r->last_pct >= 1.0) busy.push_back(r);
  std::sort(busy.begin(), busy.end(), [](auto* a, auto* b) { return a->last_pct > b->last_pct; });
  if (busy.size() > 12) busy.resize(12);
  fprintf(out, "busiest threads (%% of one core):\n");
  for (ThreadRec* r : busy) fprintf(out, "  %5.1f %%  %s\n", r->last_pct, r->name[0] ? r->name : "?");
  if (out == stdout) return;  // the screen has no room for the rest
  // Every live thread: what it is waiting on, since when, and the guest code waiting.
  const int64_t now = now_ms();
  fprintf(out, "all threads (cpu %%, guest waits done, current wait):\n");
  for (ThreadRec* r : g_threads) {
    if (!r->alive) continue;
    const char* what = r->wait_what.load();
    fprintf(out, "  %5.1f %%  %-28s K%08X %6llu  ", r->last_pct, r->name[0] ? r->name : "?",
            r->guest_self.load(), (unsigned long long)r->waits.load());
    if (what) {
      int64_t t = r->wait_timeout_ms.load();
      fprintf(out, "waits on %s %08X for %.1f s, lr %08X, timeout %lld ms (-1: none)", what,
              r->wait_object.load(), double(now - r->wait_since_ms.load()) / 1000.0,
              r->wait_lr.load(), (long long)t);
      if (uint32_t lock = r->wait_lock.load()) {
        uint32_t owner = r->wait_owner.load();
        const char* owner_name = "not a known thread";
        for (ThreadRec* o : g_threads)
          if (o->guest_self.load() == owner) owner_name = o->name[0] ? o->name : "?";
        fprintf(out,
                "\n           critical section %08X held by KTHREAD %08X (%s), on entry: "
                "lock_count %d (raw %08X) recursion %d flink %08X",
                lock, owner, owner ? owner_name : "nobody", r->wait_lock_count.load(),
                uint32_t(r->wait_lock_count.load()), r->wait_recursion.load(), r->wait_flink.load());
      }
      fputc('\n', out);
    } else {
      fprintf(out, "running\n");
    }
  }
}

void aw360_wait_owner(uint32_t lock_guest, uint32_t owner_guest, int32_t lock_count,
                      int32_t recursion, uint32_t flink) {
  if (ThreadRec* r = t_rec) {
    r->wait_lock = lock_guest;
    r->wait_owner = owner_guest;
    r->wait_lock_count = lock_count;
    r->wait_recursion = recursion;
    r->wait_flink = flink;
  }
}

void aw360_wait_begin(const char* what, uint32_t guest_lr, int64_t timeout_ms, uint32_t self_guest,
                      uint32_t object_guest) {
  ThreadRec* r = t_rec;
  if (!r) return;
  if (self_guest) r->guest_self = self_guest;
  r->wait_object = object_guest;
  r->wait_lr = guest_lr;
  r->wait_timeout_ms = timeout_ms;
  r->wait_since_ms = now_ms();
  r->wait_what = what;
  r->waits.fetch_add(1, std::memory_order_relaxed);
}

void aw360_wait_end() {
  if (ThreadRec* r = t_rec) {
    r->wait_what = nullptr;
    r->wait_lock = 0;
    r->wait_owner = 0;
  }
}

}  // extern "C"

// newlib has no timegm: UTC broken-down time to time_t (days from civil, Howard Hinnant).
extern "C" time_t timegm(struct tm* tm) {
  int y = tm->tm_year + 1900;
  const int m = tm->tm_mon + 1;
  y -= m <= 2;
  const int era = (y >= 0 ? y : y - 399) / 400;
  const unsigned yoe = unsigned(y - era * 400);
  const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + unsigned(tm->tm_mday) - 1;
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  const long long days = (long long)era * 146097 + (long long)doe - 719468;
  return time_t(days * 86400 + tm->tm_hour * 3600 + tm->tm_min * 60 + tm->tm_sec);
}

// newlib declares these but libounce has none. pread/pwrite go through the file offset
// under a lock: ReXGlue's host files are opened per guest handle, so the offset is ours.
// One lock per fd (it used to be one for all: a slow save write stalled every read).
// Calls are also counted for hitch.txt (io lines): which file, how much, how long.
#include <fcntl.h>
#include <unistd.h>
namespace {
constexpr int kFds = 256;
std::mutex g_pio_lock[kFds];
char g_fd_path[kFds][48];
std::string g_fd_full[kFds];  // the whole path (stat matches buffered writes by it)
bool g_fd_cached[kFds];       // a read-only game file: reads go through the block cache
struct IoSlow { int64_t at_ms; uint32_t ms; uint32_t bytes; char op; char path[48]; };
constexpr int kIoSlow = 48;
std::mutex g_io_lock;
IoSlow g_io_slow[kIoSlow];
uint32_t g_io_slow_n = 0;
uint64_t g_io_calls[2], g_io_bytes[2], g_io_us[2];  // [0] reads, [1] writes, since the last swap

void io_note(int fd, char op, size_t bytes, int64_t start_us, int64_t end_us) {
  const uint32_t us = uint32_t(end_us - start_us);
  std::lock_guard<std::mutex> lock(g_io_lock);
  const int w = op == 'w' || op == 'W';  // W: a coalesced write going out
  g_io_calls[w]++; g_io_bytes[w] += bytes; g_io_us[w] += us;
  if (us >= 4000 && g_io_slow_n < kIoSlow) {
    IoSlow& r = g_io_slow[g_io_slow_n++];
    r.at_ms = end_us / 1000; r.ms = us / 1000; r.bytes = uint32_t(bytes); r.op = op;
    memcpy(r.path, fd >= 0 && fd < kFds ? g_fd_path[fd] : "?", sizeof r.path);
    r.path[sizeof r.path - 1] = 0;
  }
}
int64_t now_us() {
  return std::chrono::duration_cast<std::chrono::microseconds>(
             std::chrono::steady_clock::now().time_since_epoch())
      .count();
}
std::mutex& pio_lock(int fd) { return g_pio_lock[unsigned(fd) % kFds]; }
}  // namespace

// The tail of each opened path, for the io lines.
extern "C" int __real_open(const char* path, int flags, ...);
extern "C" int __wrap_open(const char* path, int flags, ...) {
  va_list ap;
  va_start(ap, flags);
  const int mode = (flags & O_CREAT) ? va_arg(ap, int) : 0;
  va_end(ap);
  const int fd = __real_open(path, flags, mode);
  if (fd >= 0 && fd < kFds && path) {
    {
      std::lock_guard<std::mutex> lock(g_pio_lock[fd]);
      g_fd_full[fd] = path;
      g_fd_cached[fd] = (flags & O_ACCMODE) == O_RDONLY && strstr(path, "/aw360/game/") != nullptr;
    }
    const size_t len = strlen(path);
    snprintf(g_fd_path[fd], sizeof g_fd_path[fd], "%s", len > 47 ? path + len - 47 : path);
  }
  return fd;
}

// Small writes go to a copy of the file in memory: the game writes its save (SAVEDATA.DAT,
// ~52 KB) as ~1560 writes of ~50 bytes at scattered offsets, each a file system round trip
// of 2-5 ms on the SD card, so the save froze the game for 3.9 s. The first small write to
// a file under 1 MB reads it whole; writes under 4 KB land in the copy, and the bytes
// between the lowest and highest written offsets go out in one write before any other
// access to the file (read, larger write, shorter truncate, sync, close), before a stat of
// another path, and after a second without writes. Then the copy is dropped. Same bytes,
// same file: a gap past the end reads as zeros, as with the separate writes.
extern "C" int __real_close(int fd);
extern "C" void aw360_background_add(void (*fn)(void*), void* ctx);
namespace {
constexpr size_t kImageCap = 1u << 20;
struct WBuf {
  uint8_t* data = nullptr;  // kImageCap bytes
  bool active = false;      // data holds the file as it is (plus the dirty bytes)
  bool dirty = false;       // [lo, hi) not written to the file yet
  off_t lo = 0, hi = 0;
  off_t size = 0;           // the file's size once written
  int64_t last_us = 0;      // the last small write
};
WBuf g_wbuf[kFds];
std::atomic<uint32_t> g_wbuf_pending{0};  // fds with dirty bytes
std::once_flag g_wbuf_job;
// Why the bytes went out (hitch.txt "write buffer" line).
enum WhyFlush { kWhyRead, kWhyWrite, kWhyClose, kWhyTrunc, kWhySync, kWhyStat, kWhyIdle, kWhyCount };
std::atomic<uint32_t> g_wbuf_why[kWhyCount];

ssize_t raw_pwrite(int fd, const void* buf, size_t n, off_t off) {
  off_t old = lseek(fd, 0, SEEK_CUR);
  if (lseek(fd, off, SEEK_SET) < 0) return -1;
  ssize_t r = write(fd, buf, n);
  lseek(fd, old, SEEK_SET);
  return r;
}
// Writes the dirty bytes out and drops the copy. Under pio_lock(fd).
void wbuf_flush(int fd, WhyFlush why) {
  if (fd < 0 || fd >= kFds) return;
  WBuf& w = g_wbuf[fd];
  if (!w.active) return;
  if (w.dirty) {
    g_wbuf_why[why].fetch_add(1, std::memory_order_relaxed);
    const int64_t t0 = now_us();
    raw_pwrite(fd, w.data + w.lo, size_t(w.hi - w.lo), w.lo);
    io_note(fd, 'W', size_t(w.hi - w.lo), t0, now_us());
    w.dirty = false;
    g_wbuf_pending.fetch_sub(1, std::memory_order_relaxed);
  }
  w.active = false;
}
void wbuf_flush_all() {
  if (!g_wbuf_pending.load(std::memory_order_relaxed)) return;
  for (int fd = 0; fd < kFds; fd++) {
    std::lock_guard<std::mutex> lock(g_pio_lock[fd]);
    wbuf_flush(fd, kWhyStat);
  }
}
// On aw360's background writer: copies left a second without writes go out.
void wbuf_idle_flush(void*) {
  if (!g_wbuf_pending.load(std::memory_order_relaxed)) return;
  const int64_t now = now_us();
  for (int fd = 0; fd < kFds; fd++) {
    std::lock_guard<std::mutex> lock(g_pio_lock[fd]);
    if (g_wbuf[fd].dirty && now - g_wbuf[fd].last_us > 1000000) wbuf_flush(fd, kWhyIdle);
  }
}
// Reads the file into its copy (once per run of small writes). Under pio_lock(fd).
bool wbuf_open(int fd) {
  WBuf& w = g_wbuf[fd];
  if (w.active) return true;
  struct stat st;
  if (fstat(fd, &st) != 0 || st.st_size < 0 || size_t(st.st_size) > kImageCap) return false;
  if (st.st_size > 0 && g_fd_full[fd].empty()) return false;
  if (!w.data) w.data = static_cast<uint8_t*>(malloc(kImageCap));
  if (!w.data) return false;
  memset(w.data, 0, kImageCap);
  if (st.st_size > 0) {  // by path: the fd may be write-only
    const int rfd = __real_open(g_fd_full[fd].c_str(), O_RDONLY);
    if (rfd < 0) return false;
    size_t got = 0;
    while (got < size_t(st.st_size)) {
      const ssize_t r = read(rfd, w.data + got, size_t(st.st_size) - got);
      if (r <= 0) break;
      got += size_t(r);
    }
    __real_close(rfd);
    if (got != size_t(st.st_size)) return false;
  }
  w.size = st.st_size;
  w.dirty = false;
  w.active = true;
  return true;
}
}  // namespace

// Read cache for the game's read-only files (sdmc:/aw360/game/), as in the PS3 port
// (vajra ps3_vfs.c): fights stream TEXTURES.TFC / CHARTEXTURES.TFC in scattered 32-128 KB
// reads, rereading the same places, and each read is a 2-7 ms SD round trip on the thread
// that needs it. Reads go by 1 MB aligned blocks, kept (least recently used out) up to
// AW360_READ_CACHE_MB (env.txt, default 192; 0 = off). The files never change while the
// game runs: nothing to invalidate.
#include <list>
#include <unordered_map>
namespace {
constexpr size_t kBlock = 1u << 20;
struct CacheBlock {
  std::string key;  // path + '#' + block index
  uint8_t* data = nullptr;
  size_t len = 0;   // bytes valid (short at the end of a file)
};
std::mutex g_rc_lock;
std::list<CacheBlock> g_rc_lru;  // front = most recent
std::unordered_map<std::string, std::list<CacheBlock>::iterator> g_rc_map;
size_t g_rc_max_blocks = SIZE_MAX;  // set on first use
uint64_t g_rc_hits = 0, g_rc_misses = 0;

size_t rc_max_blocks() {
  if (g_rc_max_blocks == SIZE_MAX) {
    const char* v = getenv("AW360_READ_CACHE_MB");
    g_rc_max_blocks = v ? size_t(atoi(v)) : 192;
  }
  return g_rc_max_blocks;
}

// Heap left, as mimalloc counts it (libounce heap.h: whole free 64 KB units, a lower bound;
// newlib's sbrk and mallinfo don't see mimalloc's heap). The cache keeps a new block only
// while 300 MB would stay free for everything else (textures, Vulkan, the game).
size_t heap_free() { return size_t(heapGetFreeSize()); }
constexpr size_t kHeapReserve = 300u << 20;

ssize_t raw_pread(int fd, void* buf, size_t n, off_t off) {
  off_t old = lseek(fd, 0, SEEK_CUR);
  if (lseek(fd, off, SEEK_SET) < 0) return -1;
  ssize_t r = read(fd, buf, n);
  lseek(fd, old, SEEK_SET);
  return r;
}

// Copies the block's bytes from `within` on into dst (up to n); returns the count, 0 past
// the end of the file, -1 on a read error. Under pio_lock(fd).
ssize_t rc_read_block(int fd, uint64_t index, size_t within, uint8_t* dst, size_t n) {
  std::string key = g_fd_full[fd];
  key += '#';
  key += std::to_string(index);
  {
    std::lock_guard<std::mutex> lock(g_rc_lock);
    auto it = g_rc_map.find(key);
    if (it != g_rc_map.end()) {
      g_rc_lru.splice(g_rc_lru.begin(), g_rc_lru, it->second);
      const CacheBlock& b = *it->second;
      ++g_rc_hits;
      if (within >= b.len) return 0;
      const size_t c = std::min(n, b.len - within);
      memcpy(dst, b.data + within, c);
      return ssize_t(c);
    }
  }
  // A miss: read the whole block outside the cache lock (other files go on meanwhile).
  CacheBlock b;
  if (heap_free() < kHeapReserve + kBlock) return -2;  // memory is short: read directly
  b.data = static_cast<uint8_t*>(malloc(kBlock));
  if (!b.data) return -2;  // no memory: the caller reads directly
  const ssize_t r = raw_pread(fd, b.data, kBlock, off_t(index * kBlock));
  if (r < 0) {
    free(b.data);
    return -1;
  }
  b.len = size_t(r);
  const size_t c = within >= b.len ? 0 : std::min(n, b.len - within);
  if (c) memcpy(dst, b.data + within, c);
  std::lock_guard<std::mutex> lock(g_rc_lock);
  ++g_rc_misses;
  if (g_rc_map.count(key)) {  // another thread read it meanwhile
    free(b.data);
    return ssize_t(c);
  }
  b.key = key;
  g_rc_lru.push_front(std::move(b));
  g_rc_map.emplace(std::move(key), g_rc_lru.begin());
  while (g_rc_lru.size() > rc_max_blocks()) {
    CacheBlock& old = g_rc_lru.back();
    g_rc_map.erase(old.key);
    free(old.data);
    g_rc_lru.pop_back();
  }
  return ssize_t(c);
}
}  // namespace

extern "C" ssize_t pread(int fd, void* buf, size_t n, off_t off) {
  const int64_t t0 = now_us();
  ssize_t r;
  {
    std::lock_guard<std::mutex> lock(pio_lock(fd));
    wbuf_flush(fd, kWhyRead);
    if (fd >= 0 && fd < kFds && g_fd_cached[fd] && off >= 0 && n < 4 * kBlock && rc_max_blocks()) {
      uint8_t* dst = static_cast<uint8_t*>(buf);
      size_t done = 0;
      r = 0;
      while (done < n) {
        const uint64_t pos = uint64_t(off) + done;
        const ssize_t c = rc_read_block(fd, pos / kBlock, size_t(pos % kBlock), dst + done, n - done);
        if (c == -2) {  // out of memory: the rest directly
          const ssize_t d = raw_pread(fd, dst + done, n - done, off_t(pos));
          r = d < 0 ? (done ? ssize_t(done) : -1) : ssize_t(done) + d;
          done = n + 1;
          break;
        }
        if (c < 0) { r = done ? ssize_t(done) : -1; done = n + 1; break; }
        if (c == 0) break;  // end of file
        done += size_t(c);
      }
      if (done <= n) r = ssize_t(done);
    } else {
      r = raw_pread(fd, buf, n, off);
    }
  }
  io_note(fd, 'r', n, t0, now_us());
  return r;
}
extern "C" ssize_t pwrite(int fd, const void* buf, size_t n, off_t off) {
  const int64_t t0 = now_us();
  // Outside pio_lock: the background writer takes its job lock, then pio locks.
  std::call_once(g_wbuf_job, [] { aw360_background_add(wbuf_idle_flush, nullptr); });
  ssize_t r;
  {
    std::lock_guard<std::mutex> lock(pio_lock(fd));
    if (fd >= 0 && fd < kFds && n < 4096 && off >= 0 && size_t(off) + n <= kImageCap &&
        wbuf_open(fd)) {
      WBuf& w = g_wbuf[fd];
      memcpy(w.data + off, buf, n);
      const off_t end = off + off_t(n);
      if (!w.dirty) {
        w.lo = off;
        w.hi = end;
        w.dirty = true;
        g_wbuf_pending.fetch_add(1, std::memory_order_relaxed);
      } else {
        w.lo = std::min(w.lo, off);
        w.hi = std::max(w.hi, end);
      }
      w.size = std::max(w.size, end);
      w.last_us = t0;
      return ssize_t(n);
    }
    wbuf_flush(fd, kWhyWrite);
    r = raw_pwrite(fd, buf, n, off);
  }
  io_note(fd, 'w', n, t0, now_us());
  return r;
}

extern "C" int __wrap_close(int fd) {
  {
    std::lock_guard<std::mutex> lock(pio_lock(fd));
    wbuf_flush(fd, kWhyClose);
  }
  return __real_close(fd);
}
extern "C" int __real_ftruncate(int fd, off_t len);
// A length at or past the dirty bytes keeps them (they land inside the file either way):
// the copy takes the new length. A shorter one sends them out first.
extern "C" int __wrap_ftruncate(int fd, off_t len) {
  std::lock_guard<std::mutex> lock(pio_lock(fd));
  if (fd >= 0 && fd < kFds && g_wbuf[fd].active && len >= 0) {
    WBuf& w = g_wbuf[fd];
    if (!w.dirty || len >= w.hi) {
      if (size_t(len) < kImageCap) memset(w.data + len, 0, kImageCap - size_t(len));
      w.size = len;
    } else {
      wbuf_flush(fd, kWhyTrunc);
    }
  }
  return __real_ftruncate(fd, len);
}
extern "C" int __real_fsync(int fd);
extern "C" int __wrap_fsync(int fd) {
  std::lock_guard<std::mutex> lock(pio_lock(fd));
  wbuf_flush(fd, kWhySync);
  return __real_fsync(fd);
}
extern "C" int __real_stat(const char* path, struct stat* st);
// ReXGlue refreshes a file's size (stat by path) after the game queries its information,
// which the save does between writes: a file with dirty bytes reports the size it will
// have, instead of them being written out. Any other path flushes everything first.
extern "C" int __wrap_stat(const char* path, struct stat* st) {
  if (!g_wbuf_pending.load(std::memory_order_relaxed) || !path) return __real_stat(path, st);
  off_t end = -1;
  bool other = false;
  for (int fd = 0; fd < kFds; fd++) {
    std::lock_guard<std::mutex> lock(g_pio_lock[fd]);
    const WBuf& w = g_wbuf[fd];
    if (!w.dirty) continue;
    if (g_fd_full[fd] == path) end = std::max(end, w.size);
    else other = true;
  }
  if (other || end < 0) wbuf_flush_all();
  const int r = __real_stat(path, st);
  if (r == 0 && !other && end >= 0) st->st_size = end;
  return r;
}
extern "C" int creat(const char* path, mode_t mode) { return open(path, O_WRONLY | O_CREAT | O_TRUNC, mode); }

// ---- one background thread for our SD writes ---------------------------------------------
// aw360.log's sink and mantra's pipeline store each queue their records; this thread runs
// their flush jobs every half second (or at once after aw360_background_wake). One thread
// for both: the process is near its thread limit.
namespace {
struct BgJob { void (*fn)(void*); void* ctx; };
std::mutex g_bg_jobs_lock;       // held while the jobs run: removing one waits for that
std::vector<BgJob> g_bg_jobs;
std::mutex g_bg_wake_lock;
std::condition_variable g_bg_cv;
bool g_bg_woken = false;
std::once_flag g_bg_started;

void* bg_thread(void*) {
  for (;;) {
    {
      std::unique_lock<std::mutex> lock(g_bg_wake_lock);
      g_bg_cv.wait_for(lock, std::chrono::milliseconds(500), [] { return g_bg_woken; });
      g_bg_woken = false;
    }
    std::lock_guard<std::mutex> lock(g_bg_jobs_lock);
    for (const BgJob& j : g_bg_jobs) j.fn(j.ctx);
  }
  return nullptr;
}
}  // namespace

extern "C" void aw360_background_add(void (*fn)(void*), void* ctx) {
  std::call_once(g_bg_started, [] {
    pthread_t t;
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, 256 * 1024);
    pthread_create(&t, &attr, bg_thread, nullptr);
    pthread_attr_destroy(&attr);
  });
  std::lock_guard<std::mutex> lock(g_bg_jobs_lock);
  g_bg_jobs.push_back({fn, ctx});
}
// Waits for a run in progress; the job is not called again afterwards.
extern "C" void aw360_background_remove(void* ctx) {
  std::lock_guard<std::mutex> lock(g_bg_jobs_lock);
  for (size_t i = 0; i < g_bg_jobs.size(); ++i) {
    if (g_bg_jobs[i].ctx == ctx) {
      g_bg_jobs.erase(g_bg_jobs.begin() + i);
      return;
    }
  }
}
extern "C" void aw360_background_wake() {
  {
    std::lock_guard<std::mutex> lock(g_bg_wake_lock);
    g_bg_woken = true;
  }
  g_bg_cv.notify_one();
}

// ---- where the game is: the files it opens (no picture yet) ------------------------------
// UE3 loads each map as its own package (BC-FrontEnd.xxx, BC-S000_L01_....xxx), movies are
// .bik files: every new one goes to boot.txt with the time, the last ones to the screen.
namespace {
std::mutex g_files_lock;
std::string g_last_files[3];
std::chrono::steady_clock::time_point g_start = std::chrono::steady_clock::now();
}  // namespace

extern "C" void aw360_file_opened(const char* host_path) {
  const char* name = strrchr(host_path, '/');
  name = name ? name + 1 : host_path;
  const char* dot = strrchr(name, '.');
  if (!dot || (strcasecmp(dot, ".xxx") != 0 && strcasecmp(dot, ".bik") != 0)) return;
  {
    std::lock_guard<std::mutex> lock(g_files_lock);
    if (g_last_files[0] == name) return;
    g_last_files[2] = g_last_files[1];
    g_last_files[1] = g_last_files[0];
    g_last_files[0] = name;
  }
  // boot.txt is opened, appended and closed per line, on the game's thread: diag only.
  extern bool aw360_diag;
  if (!aw360_diag) return;
  char line[200];
  double t = std::chrono::duration<double>(std::chrono::steady_clock::now() - g_start).count();
  snprintf(line, sizeof line, "%7.1f s  opened %s", t, name);
  boot_mark(line);
}

// For the screen: the last packages/movies opened, newest first.
extern "C" void aw360_print_last_files(FILE* out) {
  std::lock_guard<std::mutex> lock(g_files_lock);
  fprintf(out, "last files opened:\n");
  for (const auto& f : g_last_files)
    if (!f.empty()) fprintf(out, "  %s\n", f.c_str());
}

// ---- kernel-call breadcrumbs, rewritten to sdmc:/aw360/crumbs.txt every ~100 ms ---------
extern "C" void aw360_crumb_enter(const char* name, uint32_t guest_lr) {
  ThreadRec* r = t_rec;
  if (!r) return;
  uint32_t i = r->crumb_next.load(std::memory_order_relaxed) % ThreadRec::kCrumbs;
  r->crumb_name[i].store(name, std::memory_order_relaxed);
  r->crumb_lr[i].store(guest_lr, std::memory_order_relaxed);
  r->crumb_next.store(i + 1, std::memory_order_release);
  r->in_call.store(true, std::memory_order_relaxed);
}

extern "C" void aw360_crumb_leave() {
  if (ThreadRec* r = t_rec) r->in_call.store(false, std::memory_order_relaxed);
}

extern "C" void aw360_crumbs_dump() {
  FILE* f = fopen("sdmc:/aw360/crumbs.txt", "w");
  if (!f) return;
  double t = std::chrono::duration<double>(std::chrono::steady_clock::now() - g_start).count();
  fprintf(f, "at %.2f s: each thread's last kernel calls, newest last (caller lr)\n", t);
  std::lock_guard<std::mutex> lock(g_lock);
  for (ThreadRec* r : g_threads) {
    if (!r->alive) continue;
    uint32_t next = r->crumb_next.load(std::memory_order_acquire);
    if (!next && !r->crumb_name[0].load()) continue;
    fprintf(f, "%s%s:\n", r->name[0] ? r->name : "?",
            r->in_call.load() ? "  (inside the last call)" : "");
    for (int k = 0; k < ThreadRec::kCrumbs; k++) {
      int i = (next + k) % ThreadRec::kCrumbs;
      const char* n = r->crumb_name[i].load(std::memory_order_relaxed);
      if (n) fprintf(f, "    %-40s lr %08X\n", n, r->crumb_lr[i].load(std::memory_order_relaxed));
    }
  }
  fclose(f);
}

extern "C" void aw360_prof_start();

// ---- sampling profiler (as Vajra's PPU_PROF) ---------------------------------------------
// 500 times a second, pauses the main thread, the worker on core 1 and the GPU thread for an
// instant (svcSetThreadActivity, own process), reads their PC and LR (svcGetThreadContext3)
// and counts them. Every 10 s the window goes to sdmc:/aw360/prof.txt: raw addresses plus
// aw360_prof_start's own address, to map them offline with the ELF's symbols. Nothing may
// allocate or lock while a thread is paused (it could hold that lock).
namespace {
constexpr int kProfTargets = 3;
constexpr int kProfSlots = 16384;
struct ProfEnt { uint64_t pc; uint32_t n; };
ProfEnt g_prof_pc[kProfTargets][kProfSlots], g_prof_lr[kProfTargets][kProfSlots];
uint32_t g_prof_total[kProfTargets];

void prof_add(ProfEnt* t, uint64_t pc) {
  uint32_t h = uint32_t((pc >> 2) * 2654435761u) % kProfSlots;
  for (int k = 0; k < 32; k++, h = (h + 1) % kProfSlots) {
    if (t[h].n == 0) t[h].pc = pc;
    if (t[h].pc == pc) { t[h].n++; return; }
  }
}

// Every entry seen at least twice (offline tools sort and group them by function).
void prof_dump(FILE* f, ProfEnt* t, const char* what, int k) {
  for (int h = 0; h < kProfSlots; h++)
    if (t[h].n >= 2) fprintf(f, "%s%d %llx %u\n", what, k, (unsigned long long)t[h].pc, t[h].n);
  memset(t, 0, sizeof(ProfEnt) * kProfSlots);
}

// Hitch capture: the samples of the frame in progress are also kept raw; when a guest frame
// (two swaps apart) takes at least kHitchMs, they go to sdmc:/aw360/hitch.txt in prof.txt's
// format (one "==" block per hitch), so a 100 ms stall shows what each thread was doing.
constexpr int kHitchMs = 60;
constexpr int kHitchSamples = 1024;
constexpr int kMaxHitches = 60;
uint64_t (*g_prof_swaps)() = nullptr;
bool g_prof_hitch_only = false;
struct HitchSample { uint64_t pc, lr; };
// The main thread's call chain at each sample (frame-pointer walk, the recompiled code keeps
// frame records), so a hitch shows which caller owns the time, not only the leaf.
constexpr int kStackDepth = 24;
uint64_t g_stack[kHitchSamples][kStackDepth];
uint8_t g_stack_n[kHitchSamples];
uint64_t g_stack_lo = 0, g_stack_hi = 0;  // the main thread's stack mapping
void stack_walk(uint32_t i, uint64_t fp, uint64_t sp) {
  if (i >= kHitchSamples) return;
  if (sp < g_stack_lo || sp >= g_stack_hi) {
    MemoryInfo mi{};
    u32 pi;
    g_stack_lo = g_stack_hi = 0;
    if (R_SUCCEEDED(svcQueryMemory(&mi, &pi, sp))) {
      g_stack_lo = mi.addr;
      g_stack_hi = mi.addr + mi.size;
    }
  }
  uint8_t n = 0;
  while (n < kStackDepth && fp >= sp && fp + 16 <= g_stack_hi && fp >= g_stack_lo && !(fp & 15)) {
    const uint64_t* rec = reinterpret_cast<const uint64_t*>(fp);
    const uint64_t next = rec[0], ret = rec[1];
    if (!ret) break;
    g_stack[i][n++] = ret;
    if (next <= fp) break;
    fp = next;
  }
  g_stack_n[i] = n;
}
// Guest waits the main thread was sampled in (REX_WAIT_NOTE), per swap.
struct HitchWait { const char* what; uint32_t lr; uint32_t n; };
HitchWait g_hitch_wait[16];
uint32_t g_hitch_wait_n = 0;
// Swap intervals between hitch dumps: <25, <40, <55, <70, <100, >=100 ms.
uint32_t g_frame_hist[6];
void frame_note(int64_t ms) {
  const int b = ms < 25 ? 0 : ms < 40 ? 1 : ms < 55 ? 2 : ms < 70 ? 3 : ms < 100 ? 4 : 5;
  g_frame_hist[b]++;
}
void hitch_wait_note(ThreadRec* r) {
  const char* what = r ? r->wait_what.load(std::memory_order_relaxed) : nullptr;
  if (!what) return;
  const uint32_t lr = r->wait_lr.load(std::memory_order_relaxed);
  for (uint32_t i = 0; i < g_hitch_wait_n; i++) {
    if (g_hitch_wait[i].what == what && g_hitch_wait[i].lr == lr) { g_hitch_wait[i].n++; return; }
  }
  if (g_hitch_wait_n < 16) g_hitch_wait[g_hitch_wait_n++] = {what, lr, 1};
}
void hitch_snapshot_ticks() {
  std::lock_guard<std::mutex> lock(g_lock);
  for (ThreadRec* r : g_threads) {
    if (r->alive && r->handle) r->hitch_ticks = thread_ticks(r->handle);
  }
}
HitchSample g_hitch[kProfTargets][kHitchSamples];
uint32_t g_hitch_n[kProfTargets];

void hitch_dump(int64_t since_start_ms, int64_t took_ms, uint64_t swap, const char* const* names,
                char (*label)[32]) {
  FILE* f = fopen("sdmc:/aw360/hitch.txt", "a");
  if (!f) return;
  fprintf(f, "== %.1f s, aw360_prof_start at %p, swap %llu took %lld ms\n",
          double(since_start_ms) / 1000.0, (void*)&aw360_prof_start, (unsigned long long)swap,
          (long long)took_ms);
  for (int k = 0; k < kProfTargets; k++) {
    fprintf(f, "# %d %s (%s): %u samples\n", k, names[k], label[k], g_hitch_n[k]);
    // Aggregate pc and lr (sorted runs are short: a few hundred samples).
    for (int pass = 0; pass < 2; pass++) {
      uint64_t vals[kHitchSamples];
      const uint32_t n = g_hitch_n[k];
      for (uint32_t i = 0; i < n; i++) vals[i] = pass ? g_hitch[k][i].lr : g_hitch[k][i].pc;
      std::sort(vals, vals + n);
      for (uint32_t i = 0; i < n;) {
        uint32_t j = i;
        while (j < n && vals[j] == vals[i]) j++;
        fprintf(f, "%s%d %llx %u\n", pass ? "lr" : "pc", k, (unsigned long long)vals[i], j - i);
        i = j;
      }
    }
  }
  {
    // Inclusive: every return address on a sample's chain counts once for that sample.
    static uint64_t addrs[kHitchSamples * kStackDepth];
    uint32_t m = 0;
    for (uint32_t i = 0; i < g_hitch_n[0] && i < kHitchSamples; i++) {
      for (uint8_t d = 0; d < g_stack_n[i]; d++) {
        bool dup = false;
        for (uint8_t e = 0; e < d; e++) dup |= g_stack[i][e] == g_stack[i][d];
        if (!dup) addrs[m++] = g_stack[i][d];
      }
    }
    std::sort(addrs, addrs + m);
    for (uint32_t i = 0; i < m;) {
      uint32_t j = i;
      while (j < m && addrs[j] == addrs[i]) j++;
      if (j - i >= 2) fprintf(f, "st0 %llx %u\n", (unsigned long long)addrs[i], j - i);
      i = j;
    }
  }
  fprintf(f, "frames since the last hitch: <25 ms %u, <40 %u, <55 %u, <70 %u, <100 %u, more %u\n",
          g_frame_hist[0], g_frame_hist[1], g_frame_hist[2], g_frame_hist[3], g_frame_hist[4],
          g_frame_hist[5]);
  for (uint32_t& b : g_frame_hist) b = 0;
  for (uint32_t i = 0; i < g_hitch_wait_n; i++) {
    fprintf(f, "wait main %u samples: %s (guest lr %08x)\n", g_hitch_wait[i].n, g_hitch_wait[i].what,
            g_hitch_wait[i].lr);
  }
  {
    std::lock_guard<std::mutex> lock(g_lock);
    for (ThreadRec* r : g_threads) {
      if (!r->alive || !r->handle || !r->hitch_ticks) continue;
      const uint64_t t = thread_ticks(r->handle);
      const double ms = t > r->hitch_ticks ? double(t - r->hitch_ticks) * 32e-6 : 0;
      if (ms >= 2) fprintf(f, "cpu %.0f ms %s (placed %d)\n", ms, r->name[0] ? r->name : "?", r->placed);
    }
  }
  {
    std::lock_guard<std::mutex> lock(g_io_lock);
    fprintf(f, "io reads %llu calls %llu KB %llu ms, writes %llu calls %llu KB %llu ms\n",
            (unsigned long long)g_io_calls[0], (unsigned long long)(g_io_bytes[0] >> 10),
            (unsigned long long)(g_io_us[0] / 1000), (unsigned long long)g_io_calls[1],
            (unsigned long long)(g_io_bytes[1] >> 10), (unsigned long long)(g_io_us[1] / 1000));
    {
      std::lock_guard<std::mutex> rc(g_rc_lock);
      fprintf(f, "read cache: %zu MB, %llu hits, %llu misses (since start), heap free %zu MB\n",
              g_rc_lru.size(), (unsigned long long)g_rc_hits, (unsigned long long)g_rc_misses,
              heap_free() >> 20);
      fprintf(f, "heap total %llu MB\n", (unsigned long long)(heapGetTotalSize() >> 20));
      fprintf(f, "write buffer out by: read %u, write %u, close %u, truncate %u, sync %u, stat %u, idle %u\n",
              g_wbuf_why[kWhyRead].load(), g_wbuf_why[kWhyWrite].load(), g_wbuf_why[kWhyClose].load(),
              g_wbuf_why[kWhyTrunc].load(), g_wbuf_why[kWhySync].load(), g_wbuf_why[kWhyStat].load(),
              g_wbuf_why[kWhyIdle].load());
    }
    for (uint32_t i = 0; i < g_io_slow_n; i++) {
      const IoSlow& r = g_io_slow[i];
      fprintf(f, "io %c %u B %u ms %s\n", r.op, r.bytes, r.ms, r.path);
    }
  }
  fclose(f);
}

void io_reset() {
  std::lock_guard<std::mutex> lock(g_io_lock);
  g_io_slow_n = 0;
  for (int w = 0; w < 2; w++) g_io_calls[w] = g_io_bytes[w] = g_io_us[w] = 0;
}

void* prof_thread(void*) {
  svcSetThreadCoreMask(CUR_THREAD_HANDLE, 5, kCoresShared);
  const char* names[kProfTargets] = {"main", "core1 worker", "GPU Commands"};
  Handle handle[kProfTargets] = {};
  ThreadRec* rec[kProfTargets] = {};
  char label[kProfTargets][32] = {};
  alignas(16) ThreadContext ctx;
  int64_t last_scan = 0, last_dump = now_ms(), start = now_ms();
  uint64_t last_swap = g_prof_swaps ? g_prof_swaps() : 0;
  int64_t last_swap_ms = start;
  int hitches = 0;
  for (;;) {
    const int64_t now = now_ms();
    if (g_prof_swaps) {
      const uint64_t sw = g_prof_swaps();
      if (sw != last_swap) {
        if (last_swap) frame_note(now - last_swap_ms);
        if (now - last_swap_ms >= kHitchMs && hitches < kMaxHitches && last_swap) {
          ++hitches;
          hitch_dump(now - start, now - last_swap_ms, sw, names, label);
        }
        last_swap = sw;
        last_swap_ms = now;
        for (int k = 0; k < kProfTargets; k++) g_hitch_n[k] = 0;
        io_reset();
        g_hitch_wait_n = 0;
        hitch_snapshot_ticks();
      }
    }
    if (now - last_scan > 1000) {
      last_scan = now;
      std::lock_guard<std::mutex> lock(g_lock);
      for (int k = 0; k < kProfTargets; k++) handle[k] = 0, rec[k] = nullptr;
      for (ThreadRec* r : g_threads) {
        if (!r->alive || !r->handle) continue;
        int k = strncmp(r->name, "Main XThread", 12) == 0 ? 0
                : r == g_own_core1                        ? 1
                : strncmp(r->name, "GPU Commands", 12) == 0 ? 2
                                                            : -1;
        if (k >= 0) { handle[k] = r->handle; rec[k] = r; snprintf(label[k], 32, "%s", r->name); }
      }
    }
    for (int k = 0; k < kProfTargets; k++) {
      if (!handle[k] || R_FAILED(svcSetThreadActivity(handle[k], ThreadActivity_Paused))) continue;
      const Result rc = svcGetThreadContext3(&ctx, handle[k]);
      svcSetThreadActivity(handle[k], ThreadActivity_Runnable);
      if (R_FAILED(rc)) continue;
      prof_add(g_prof_pc[k], ctx.pc.x);
      prof_add(g_prof_lr[k], ctx.lr);
      if (k == 0 && g_hitch_n[0] < kHitchSamples) stack_walk(g_hitch_n[0], ctx.fp, ctx.sp);
      if (g_hitch_n[k] < kHitchSamples) g_hitch[k][g_hitch_n[k]++] = {ctx.pc.x, ctx.lr};
      if (k == 0) hitch_wait_note(rec[0]);
      g_prof_total[k]++;
    }
    if (!g_prof_hitch_only && now - last_dump >= 10000) {
      last_dump = now;
      if (FILE* f = fopen("sdmc:/aw360/prof.txt", "a")) {
        fprintf(f, "== %.1f s, aw360_prof_start at %p\n", double(now - start) / 1000.0,
                (void*)&aw360_prof_start);
        for (int k = 0; k < kProfTargets; k++) {
          fprintf(f, "# %d %s (%s): %u samples\n", k, names[k], label[k], g_prof_total[k]);
          prof_dump(f, g_prof_pc[k], "pc", k);
          prof_dump(f, g_prof_lr[k], "lr", k);
          g_prof_total[k] = 0;
        }
        fclose(f);
      }
    }
    svcSleepThread(2'000'000);  // ~500 samples a second per thread
  }
  return nullptr;
}
}  // namespace

extern "C" void aw360_prof_set_swaps(uint64_t (*swaps)()) { g_prof_swaps = swaps; }
// hitch.txt only: no 10 s prof.txt dump (its SD write was itself a hitch every 10 s).
extern "C" void aw360_prof_hitch_only() { g_prof_hitch_only = true; }

extern "C" void aw360_prof_start() {
  remove("sdmc:/aw360/prof.txt");
  remove("sdmc:/aw360/hitch.txt");
  pthread_t t;
  pthread_attr_t attr;
  pthread_attr_init(&attr);
  pthread_attr_setstacksize(&attr, 256 * 1024);
  pthread_create(&t, &attr, prof_thread, nullptr);
  pthread_attr_destroy(&attr);
}

// The app's own main thread (pad, screen, figures) off cores 0 and 1.
extern "C" void aw360_place_self_shared() {
  svcSetThreadCoreMask(CUR_THREAD_HANDLE, 4, kCoresShared);
}
