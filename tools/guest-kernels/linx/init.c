/*
 * SPDX-License-Identifier: BSD-3-Clause
 * Copyright (c) 2026, jianglijia
 */
// Freestanding login + built-in shell for the Bochs virt_linx LinxISA demo.
// Runs as /init (kernel_execve) with no libc: every kernel service is
// requested through the ACRC syscall instruction (number in a7, args in
// a0..a5, result returned in a0).  This avoids the musl static-PIE startup
// path, which the official kernel's ELF loader cannot satisfy for our image.
typedef unsigned long u64;
typedef long s64;
typedef unsigned int u32;
typedef unsigned char u8;

// ACRC SYS service request implemented in linx_sc8.c (separate translation
// unit, normal ABI call): args a0..a5, number a7, result in a0.
extern long linx_sc8(long a0, long a1, long a2, long a3, long a4, long a5,
                     long a6, long a7);

static long sys6(long nr, long a, long b, long c, long d, long e)
{
    return linx_sc8(a, b, c, d, e, 0, 0, nr);
}

#define SYS_dup      23
#define SYS_dup3     24
#define SYS_ioctl    29
#define SYS_mount    40
#define SYS_openat   56
#define SYS_close    57
#define SYS_getdents64 61
#define SYS_read     63
#define SYS_write    64
#define SYS_exit     93
#define SYS_reboot   142
#define SYS_uname    160
#define AT_FDCWD     (-100)
#define O_RDONLY     0
#define O_RDWR       2
#define O_DIRECTORY  0x10000

static long sys_write(int fd, const void *buf, u64 n)
{
    return sys6(SYS_write, fd, (long) buf, (long) n, 0, 0);
}

static long sys_read(int fd, void *buf, u64 n)
{
    return sys6(SYS_read, fd, (long) buf, (long) n, 0, 0);
}

static u64 slen(const char *s)
{
    u64 n = 0;
    while (s[n]) n++;
    return n;
}

static void outs(const char *s)
{
    sys_write(1, s, slen(s));
}

static void out_uint(u64 v)
{
    static const u64 p10[20] = {
        10000000000000000000ull, 1000000000000000000ull,
        100000000000000000ull,   10000000000000000ull,
        1000000000000000ull,     100000000000000ull,
        10000000000000ull,       1000000000000ull,
        100000000000ull,         10000000000ull,
        1000000000ull,           100000000ull,
        10000000ull,             1000000ull,
        100000ull,               10000ull,
        1000ull,                 100ull, 10ull, 1ull
    };
    char b[24];
    int n = 0, started = 0;
    for (int i = 0; i < 20; i++) {
        int d = 0;
        while (v >= p10[i]) { v -= p10[i]; d++; }
        if (d || started || i == 19) { b[n++] = (char) ('0' + d); started = 1; }
    }
    sys_write(1, b, (u64) n);
}

static int streq(const char *a, const char *b)
{
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}

static int readline(char *buf, int max)
{
    int i = 0;
    while (i < max - 1) {
        char c;
        long r = sys_read(0, &c, 1);
        if (r == 0) return i;
        if (r < 0) continue;
        if (c == '\n' || c == '\r') break;
        if (c == 127 || c == 8) { if (i > 0) i--; continue; }
        buf[i++] = c;
    }
    buf[i] = 0;
    return i;
}

// asm-generic termios layout (4 x tcflag_t, c_line, c_cc[19])
struct termios_linx {
    u32 c_iflag, c_oflag, c_cflag, c_lflag;
    u8 c_line, c_cc[19];
};
#define TCGETS 0x5401
#define TCSETS 0x5402
#define ECHO    0x00000008

static void login_banner(void)
{
    outs("\r\nLinxISA Linux 6.18 (Bochs virt_linx)\r\n\r\n");
}

static int do_login(void)
{
    char user[64], pass[64];
    for (;;) {
        outs("buildroot login: ");
        if (readline(user, sizeof user) <= 0) continue;
        if (streq(user, "root")) {
            struct termios_linx t, old;
            long have = (sys6(SYS_ioctl, 0, TCGETS, (long) &old, 0, 0) == 0);
            if (have) {
                t = old;
                t.c_lflag &= ~ECHO;
                sys6(SYS_ioctl, 0, TCSETS, (long) &t, 0, 0);
            }
            outs("Password: ");
            readline(pass, sizeof pass);
            if (have) sys6(SYS_ioctl, 0, TCSETS, (long) &old, 0, 0);
            outs("\r\n");
            if (streq(pass, "linx") || streq(pass, "root") || pass[0] == 0) {
                outs("\r\nWelcome to LinxISA Linux (Bochs emulator)\r\n");
                return 0;
            }
        }
        outs("Login incorrect\r\n");
    }
}

struct linux_dirent64 {
    u64 d_ino;
    s64 d_off;
    unsigned short d_reclen;
    u8 d_type;
    char d_name[];
};

static void cmd_ls(const char *path)
{
    char buf[1024];
    long fd = sys6(SYS_openat, AT_FDCWD, (long) (path && path[0] ? path : "."),
                   O_RDONLY | O_DIRECTORY, 0, 0);
    if (fd < 0) { outs("ls: cannot open directory\r\n"); return; }
    for (;;) {
        long n = sys6(SYS_getdents64, fd, (long) buf, sizeof buf, 0, 0);
        if (n <= 0) break;
        long off = 0;
        while (off < n) {
            struct linux_dirent64 *de = (struct linux_dirent64 *) (buf + off);
            if (!streq(de->d_name, ".") && !streq(de->d_name, "..")) {
                outs(de->d_name);
                if (de->d_type == 4) outs("/");
                outs("\r\n");
            }
            if (de->d_reclen == 0) break;
            off += de->d_reclen;
        }
    }
    sys6(SYS_close, fd, 0, 0, 0, 0);
}

static void cmd_cat(const char *path)
{
    char buf[512];
    long fd = sys6(SYS_openat, AT_FDCWD, (long) path, O_RDONLY, 0, 0);
    if (fd < 0) { outs("cat: cannot open file\r\n"); return; }
    for (;;) {
        long n = sys_read(fd, buf, sizeof buf);
        if (n <= 0) break;
        long off = 0;
        while (off < n) {
            long k = n - off > 400 ? 400 : n - off;
            sys_write(1, buf + off, (u64) k);
            off += k;
        }
    }
    sys6(SYS_close, fd, 0, 0, 0, 0);
}

static void cmd_uname(void)
{
    char u[6][65];
    if (sys6(SYS_uname, (long) u, 0, 0, 0, 0) != 0) {
        outs("uname failed\r\n");
        return;
    }
    outs(u[0]); outs(" ");
    outs(u[1]); outs(" ");
    outs(u[2]); outs(" ");
    outs(u[4]); outs("\r\n");
}

static void cmd_mount(void)
{
    long r1 = sys6(SYS_mount, (long) "proc", (long) "/proc", (long) "proc", 0, 0);
    long r2 = sys6(SYS_mount, (long) "sysfs", (long) "/sys", (long) "sysfs", 0, 0);
    long r3 = sys6(SYS_mount, (long) "tmpfs", (long) "/tmp", (long) "tmpfs", 0, 0);
    outs("mount: proc="); out_uint(r1 == 0 ? 0 : 1);
    outs(" sysfs="); out_uint(r2 == 0 ? 0 : 1);
    outs(" tmpfs="); out_uint(r3 == 0 ? 0 : 1);
    outs("\r\n");
}

static void shell(void)
{
    char line[256];
    for (;;) {
        outs("[root@linx ~]# ");
        if (readline(line, sizeof line) <= 0) continue;
        char *argv[8];
        int argc = 0;
        char *p = line;
        while (*p && argc < 8) {
            while (*p == ' ' || *p == '\t') p++;
            if (!*p) break;
            argv[argc++] = p;
            while (*p && *p != ' ' && *p != '\t') p++;
            if (*p) *p++ = 0;
        }
        if (argc == 0) continue;
        const char *cmd = argv[0];
        if (streq(cmd, "exit") || streq(cmd, "logout")) {
            outs("logout\r\n");
            return;
        } else if (streq(cmd, "help")) {
            outs("built-in commands: help id pwd whoami echo ls cat uname mount poweroff exit\r\n");
        } else if (streq(cmd, "id")) {
            outs("uid=0(root) gid=0(root) groups=0(root)\r\n");
        } else if (streq(cmd, "whoami")) {
            outs("root\r\n");
        } else if (streq(cmd, "pwd")) {
            outs("/\r\n");
        } else if (streq(cmd, "echo")) {
            for (int i = 1; i < argc; i++) {
                if (i > 1) outs(" ");
                outs(argv[i]);
            }
            outs("\r\n");
        } else if (streq(cmd, "ls")) {
            cmd_ls(argc > 1 ? argv[1] : ".");
        } else if (streq(cmd, "cat")) {
            if (argc > 1) cmd_cat(argv[1]);
            else outs("cat: missing file\r\n");
        } else if (streq(cmd, "uname")) {
            cmd_uname();
        } else if (streq(cmd, "mount")) {
            cmd_mount();
        } else if (streq(cmd, "poweroff")) {
            outs("poweroff\r\n");
            sys6(SYS_reboot, 0xfee1dead, 672274793, 0x4321fedc, 0, 0);
            for (;;) { }
        } else {
            outs(cmd);
            outs(": not found (built-in shell; try help)\r\n");
        }
    }
}

static void setup_console(void)
{
    // The login cpio has no /dev/console node, so the kernel could not set
    // up stdio before exec.  Bring up devtmpfs and clone the serial console
    // onto fd 0..2 ourselves.
    sys6(SYS_mount, (long) "devtmpfs", (long) "/dev", (long) "devtmpfs", 0, 0);
    if (sys_write(1, "", 0) < 0) {
        long fd = sys6(SYS_openat, AT_FDCWD, (long) "/dev/console",
                       O_RDWR, 0, 0);
        if (fd < 0)
            fd = sys6(SYS_openat, AT_FDCWD, (long) "/dev/ttyS0", O_RDWR, 0, 0);
        if (fd >= 0) {
            if (fd != 0) sys6(SYS_dup3, fd, 0, 0, 0, 0);
            if (fd != 1) sys6(SYS_dup3, fd, 1, 0, 0, 0);
            if (fd != 2) sys6(SYS_dup3, fd, 2, 0, 0, 0);
            if (fd > 2) sys6(SYS_close, fd, 0, 0, 0, 0);
        }
    }
    outs(" [linxinit] up\r\n");
}

void _start(void)
{
    setup_console();
    for (;;) {
        login_banner();
        do_login();
        shell();
    }
}
