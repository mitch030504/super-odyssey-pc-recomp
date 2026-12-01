// The host-folder filesystem (runtime/services/fs.c: fsp-srv's IFile and IDirectory on the SD card / save data): when
// the guest closes the object - its last session or domain slot, runtime/ipc.c service_release -> Service.on_close -
// the host fd / DIR must be closed too. On Windows a file that is still open elsewhere cannot be deleted or renamed, so
// SMOO-Plus' read-then-delete of sd:/SMOO-Plus/settings.byml failed with EACCES (the SDK aborted on 0x1f4002).
// `make test-fs-hostfs`.
//
// The service is driven the way the runtime reaches it: service_lookup("fsp-srv") finds it in the SERVICES registry
// (runtime/ipc.c), and the objects it returns carry their own handlers, called through Service.handler (as
// tests/ssl_trace_test.c does for ssl). Everything happens in a temporary folder; no game files, no guest thread.
// A POSIX host: /proc/self/fd counts the descriptors, fcntl(F_GETFD) checks the file's.
#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "../runtime/hle.h"
#include "../runtime/ipc.h"
#include "../runtime/mods.h"

// services/fs.c's test accessor: the host fd behind an IFile (the guest never sees it).
int test_fs_file_fd(Service *s);

// ---- the rest of the runtime fs.c reaches, none of it on this test's paths
Game g_game;
const char *g_romfs_dir = "";

uint64_t plat_now_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
}

const char *rt_data_root(void) { return "/tmp"; }
void rt_fail(const char *msg) {
    fprintf(stderr, "rt_fail: %s\n", msg);
    exit(2);
}
void rt_fatal_trace(void) { exit(2); }
Module *loader_module(const char *name) {
    (void)name;
    return NULL;
}

int mods_files(ModFile **out) {
    *out = NULL;
    return 0;
}
ModFile *mods_find(ModFile *v, int n, const char *rel) {
    (void)v, (void)n, (void)rel;
    return NULL;
}
void mods_tally(int mod, int what) { (void)mod, (void)what; }
void mods_files_free(ModFile *v, int n) { (void)v, (void)n; }

uint8_t *yaz0_decode(const uint8_t *in, size_t n, size_t *out_n) {
    (void)in, (void)n;
    *out_n = 0;
    return NULL;
}
uint8_t *yaz0_store(const uint8_t *d, size_t n, const uint8_t *like, size_t *out_n) {
    (void)d, (void)n, (void)like;
    *out_n = 0;
    return NULL;
}
uint8_t *sarc_fill_missing(const uint8_t *mod, size_t mod_n, const uint8_t *orig, size_t orig_n, size_t *out_n,
                           int *added) {
    (void)mod, (void)mod_n, (void)orig, (void)orig_n;
    *out_n = 0, *added = 0;
    return NULL;
}

// runtime/ipc.c's only kernel dependencies: one session, always handle 0x101.
static KObject *g_session_obj;

uint32_t kernel_new_handle(KObject *o) {
    g_session_obj = o;
    return 0x101;
}
KObject *handle_get(uint32_t h) { return h == 0x101 ? g_session_obj : NULL; }

// ------------------------------------------------------------------ one IPC request
typedef struct {
    uint8_t raw[0x200];   // the command's data
    uint8_t data[0x200];  // the response's data
    IpcReq req;
    IpcResp resp;
} Call;

static void call_init(Call *c, uint32_t cmd) {
    memset(c, 0, sizeof *c);
    c->req.cmd = cmd;
    c->req.data = c->raw;
}

static void in32(Call *c, int32_t v) { memcpy(c->raw + c->req.data_size, &v, 4), c->req.data_size += 4; }

static void in64(Call *c, uint64_t v) { memcpy(c->raw + c->req.data_size, &v, 8), c->req.data_size += 8; }

// A guest buffer: in (a: the command's input) or out (b: what it answers into). Guest addresses are host addresses.
static void buf(Call *c, void *mem, uint64_t size, bool is_out) {
    if (is_out) {
        IpcBuf *b = &c->req.b[c->req.nb++];
        b->addr = (uint64_t)(uintptr_t)mem, b->size = size;
    } else {
        IpcBuf *a = &c->req.a[c->req.na++];
        a->addr = (uint64_t)(uintptr_t)mem, a->size = size;
    }
}

static void call_run(Call *c, Service *s) {
    memset(&c->resp, 0, sizeof c->resp);
    s->handler(s, &c->req, &c->resp);
    memcpy(c->data, c->resp.data, c->resp.data_size < sizeof c->data ? c->resp.data_size : sizeof c->data);
}

static int64_t out_i64(Call *c, int off) {
    int64_t v;
    memcpy(&v, c->data + off, 8);
    return v;
}

// The guest's own close: a type-2 message on the object's session handle (runtime/ipc.c), which is what ends in
// service_release -> on_close. The runtime wraps each returned object in a session (refs 1) - so does this.
static bool guest_close(Service *svc) {
    static KSession sess;
    static uint32_t msg[0x100];
    static Cpu cpu;
    memset(&sess, 0, sizeof sess);
    memset(&cpu, 0, sizeof cpu);
    memset(msg, 0, sizeof msg);
    sess.obj.type = KOBJ_SESSION;
    sess.svc = svc;
    svc->refs = 1;
    g_session_obj = &sess.obj;
    msg[0] = 2;  // message type: close
    cpu.tpidrro = (uint64_t)(uintptr_t)msg;
    return ipc_handle_request(&cpu, 0x101) == 0;
}

// ------------------------------------------------------------------ checks
static int checks, failures;

static void check(int cond, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
static void check(int cond, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    checks++;
    fprintf(stdout, "%s ", cond ? "PASS" : "FAIL");
    vfprintf(stdout, fmt, ap);
    fputc('\n', stdout);
    if (!cond) failures++;
    va_end(ap);
}

// The process's open host descriptors (the DIR this reads through included: every call counts that one the same way).
// -1: no /proc/self/fd (the checks that need it are skipped).
static int fd_count(void) {
    DIR *d = opendir("/proc/self/fd");
    if (!d) return -1;
    int n = 0;
    while (readdir(d)) n++;
    closedir(d);
    return n;
}

static bool temp_dir(char *out, size_t n) {
    const char *base = getenv("TMPDIR");
    if (!base || !*base) base = "/tmp";
    snprintf(out, n, "%s/fs-hostfs.XXXXXX", base);
    return mkdtemp(out) != NULL;
}

// ------------------------------------------------------------------ the service
int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    char root[512];
    if (!temp_dir(root, sizeof root)) {
        perror("mkdtemp");
        return 2;
    }
    setenv("ODYSSEY_SAVE_DIR", root, 1);  // open_host_fs's scratch root (as the benches use)

    Service *fsp = service_lookup("fsp-srv");
    check(fsp && !strcmp(fsp->name, "fsp-srv"), "service_lookup(\"fsp-srv\") found the service");
    if (!fsp) return 2;

    Call c;
    call_init(&c, 18);  // OpenSdCardFileSystem
    call_run(&c, fsp);
    check(c.resp.result == 0 && c.resp.nobjects == 1, "OpenSdCardFileSystem: result %#x, %d object(s)", c.resp.result,
          c.resp.nobjects);
    if (c.resp.nobjects != 1) return 2;
    Service *fs = c.resp.objects[0];
    check(fs && !strcmp(fs->name, "IFileSystem") && fs->on_close, "the object is IFileSystem, with an on_close");

    // ---- an IFile: open, write, "the guest closes it", the host fd is gone and the file can be deleted
    int fds0 = fd_count();
    call_init(&c, 0);  // CreateFile(option, size)
    in32(&c, 0), in64(&c, 0);
    buf(&c, (void *)"file.bin", sizeof "file.bin", false);
    call_run(&c, fs);
    check(c.resp.result == 0, "CreateFile(file.bin): result %#x", c.resp.result);

    call_init(&c, 8);  // OpenFile(mode)
    in32(&c, 2);       // read/write
    buf(&c, (void *)"file.bin", sizeof "file.bin", false);
    call_run(&c, fs);
    check(c.resp.result == 0 && c.resp.nobjects == 1, "OpenFile(file.bin): result %#x, %d object(s)", c.resp.result,
          c.resp.nobjects);
    if (c.resp.nobjects != 1) return 2;
    Service *file = c.resp.objects[0];
    check(file && !strcmp(file->name, "IFile") && file->on_close, "the object is IFile, with an on_close");

    int fd = test_fs_file_fd(file);
    check(fd >= 0 && fcntl(fd, F_GETFD) != -1, "the IFile has an open host fd %d", fd);
    if (fds0 >= 0) check(fd_count() == fds0 + 1, "one more host fd while it is open: %d -> %d", fds0, fd_count());

    call_init(&c, 1);  // Write(option, offset, size) <- A
    in32(&c, 0), in32(&c, 0), in64(&c, 0), in64(&c, 4);
    buf(&c, (void *)"abcd", 4, false);
    call_run(&c, file);
    check(c.resp.result == 0, "Write: result %#x", c.resp.result);

    char got[4] = {0};
    call_init(&c, 0);  // Read(option, offset, size) -> B
    in32(&c, 0), in32(&c, 0), in64(&c, 0), in64(&c, 4);
    buf(&c, got, sizeof got, true);
    call_run(&c, file);
    check(c.resp.result == 0 && !memcmp(got, "abcd", 4), "Read -> \"%.4s\"", got);

    check(guest_close(file), "the guest's close message (type 2) ended on IFile.on_close");
    check(file->state == NULL, "IFile closed: its state is dropped");
    int closed = fcntl(fd, F_GETFD), closed_errno = errno;
    check(closed == -1 && closed_errno == EBADF, "the host fd %d is closed (fcntl(F_GETFD): %s)", fd,
          closed == -1 ? strerror(closed_errno) : "still open");
    if (fds0 >= 0) check(fd_count() == fds0, "no host fd left: %d -> %d", fds0, fd_count());
    file->on_close(file);  // (a close is not repeated: a second one must be a no-op, never a double close)
    check(file->state == NULL, "a second IFile close is a no-op");

    call_init(&c, 1);  // DeleteFile
    buf(&c, (void *)"file.bin", sizeof "file.bin", false);
    call_run(&c, fs);
    check(c.resp.result == 0, "DeleteFile after the close: result %#x (Windows: EACCES while a handle is open)",
          c.resp.result);
    char host[1200];
    snprintf(host, sizeof host, "%s/sdcard/file.bin", root);
    check(access(host, F_OK) != 0, "%s is gone from the host", host);

    // ---- an IDirectory: open, "the guest closes it", its DIR's fd is gone and the folder can be deleted
    call_init(&c, 2);  // CreateDirectory
    buf(&c, (void *)"dir", sizeof "dir", false);
    call_run(&c, fs);
    check(c.resp.result == 0, "CreateDirectory(dir): result %#x", c.resp.result);

    int fds1 = fd_count();
    call_init(&c, 9);  // OpenDirectory(mode)
    in32(&c, 3);       // files and directories
    buf(&c, (void *)"dir", sizeof "dir", false);
    call_run(&c, fs);
    check(c.resp.result == 0 && c.resp.nobjects == 1, "OpenDirectory(dir): result %#x, %d object(s)", c.resp.result,
          c.resp.nobjects);
    if (c.resp.nobjects != 1) return 2;
    Service *dir = c.resp.objects[0];
    check(dir && !strcmp(dir->name, "IDirectory") && dir->on_close, "the object is IDirectory, with an on_close");
    if (fds1 >= 0) check(fd_count() == fds1 + 1, "one more host fd while the DIR is open: %d -> %d", fds1, fd_count());

    call_init(&c, 1);  // GetEntryCount
    call_run(&c, dir);
    check(c.resp.result == 0 && c.resp.data_size == 8 && out_i64(&c, 0) == 0, "GetEntryCount -> %lld",
          (long long)out_i64(&c, 0));

    check(guest_close(dir), "the guest's close message (type 2) ended on IDirectory.on_close");
    check(dir->state == NULL, "IDirectory closed: its state is dropped");
    if (fds1 >= 0) check(fd_count() == fds1, "the DIR's fd is closed: %d -> %d", fds1, fd_count());
    dir->on_close(dir);
    check(dir->state == NULL, "a second IDirectory close is a no-op");

    call_init(&c, 3);  // DeleteDirectory
    buf(&c, (void *)"dir", sizeof "dir", false);
    call_run(&c, fs);
    check(c.resp.result == 0, "DeleteDirectory after the close: result %#x", c.resp.result);
    snprintf(host, sizeof host, "%s/sdcard/dir", root);
    check(access(host, F_OK) != 0, "%s is gone from the host", host);

    // ---- the file system object itself: freed, no host handle (it only holds the root path)
    fs->on_close(fs);
    check(fs->state == NULL, "IFileSystem closed: its state is dropped");

    snprintf(host, sizeof host, "%s/sdcard", root);
    rmdir(host);
    rmdir(root);
    printf("%d checks, %d failed\n", checks, failures);
    return failures ? 1 : 0;
}
