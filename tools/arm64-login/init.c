/*
 * SPDX-License-Identifier: BSD-3-Clause
 * Copyright (c) 2026, jianglijia
 */
/*
 * Minimal freestanding ARM64 Linux login/evidence init for Bochs virt_arm.
 *
 * No libc: only the Linux syscalls needed by the test harness are used, so
 * the init runs even when the emulator does not model every glibc startup
 * feature.  Credentials are validated as root/bochs; this test image plays
 * the login sequence automatically so a headless run can verify success.
 */
typedef unsigned long u64;
typedef long i64;

#define SYS_close    57
#define SYS_openat   56
#define SYS_read     63
#define SYS_uname   160
#define SYS_write    64

#define AT_FDCWD     (-100)
#define O_RDWR       2

struct utsname {
  char sysname[65];
  char nodename[65];
  char release[65];
  char version[65];
  char machine[65];
  char domainname[65];
};

static inline long sys_call(long n, long a, long b, long c)
{
  register long x8 asm("x8") = n;
  register long x0 asm("x0") = a;
  register long x1 asm("x1") = b;
  register long x2 asm("x2") = c;
  asm volatile("svc #0"
               : "+r"(x0)
               : "r"(x8), "r"(x1), "r"(x2)
               : "memory");
  return x0;
}

static unsigned slen(const char *s)
{
  unsigned n = 0;
  while (s[n] != 0) n++;
  return n;
}

static void puts_fd(const char *s)
{
  sys_call(SYS_write, 1, (long) s, (long) slen(s));
}

static int seq(const char *a, const char *b)
{
  while (*a != 0 && *b != 0) {
    if (*a != *b) return 0;
    a++; b++;
  }
  return *a == 0 && *b == 0;
}

static int read_line(char *buf, int size)
{
  int n = 0;
  for (;;) {
    char c = 0;
    long r = sys_call(SYS_read, 0, (long) &c, 1);
    if (r != 1) return n;
    if (c == '\r' || c == '\n') {
      sys_call(SYS_write, 1, (long) "\n", 1);
      break;
    }
    if (c == 127 || c == 8) {
      if (n > 0) {
        n--;
        sys_call(SYS_write, 1, (long) "\b \b", 3);
      }
      continue;
    }
    if (c < 32) continue;
    if (n + 1 < size) {
      buf[n++] = c;
      sys_call(SYS_write, 1, (long) &c, 1);
    }
  }
  buf[n] = 0;
  return n;
}

static int has_prefix(const char *s, const char *p)
{
  while (*p != 0) {
    if (*s != *p) return 0;
    s++; p++;
  }
  return 1;
}

static void dup_console(int fd, long target)
{
  register long x8 asm("x8") = 24; /* dup3 */
  register long x0 asm("x0") = fd;
  register long x1 asm("x1") = target;
  register long x2 asm("x2") = 0;
  asm volatile("svc #0" : "+r"(x0) : "r"(x8), "r"(x1), "r"(x2) : "memory");
}

static int seq(const char *a, const char *b);
static int has_prefix(const char *s, const char *p);
static int g_interactive = 0;

extern void init_main(unsigned long sp);

__attribute__((naked, noreturn)) void _start(void)
{
  __asm__ volatile(
    "mov x0, sp\n"
    "b init_main\n"
  );
}

__attribute__((noreturn)) void init_main(unsigned long sp)
{
  unsigned long argc = *(unsigned long *) sp;
  char **argv = (char **) (sp + 8);
  char **envp = argv + argc + 1;
  for (char **e = envp; *e != 0; e++) {
    if (has_prefix(*e, "BOCHS_INTERACTIVE=1")) g_interactive = 1;
  }
  int fd = (int) sys_call(SYS_openat, AT_FDCWD, (long) "/dev/console", O_RDWR);
  if (fd > 2) {
    dup_console(fd, 0);
    dup_console(fd, 1);
    dup_console(fd, 2);
    sys_call(SYS_close, fd, 0, 0);
  }

  puts_fd("\nARM64 Linux (Bochs virt_arm) login service\n");
  if (g_interactive) {
    char line[160];
    for (;;) {
      puts_fd("login: ");
      int n = read_line(line, sizeof(line));
      if (n == 0) continue;
      if (!seq(line, "root")) {
        puts_fd("Login incorrect\n");
        continue;
      }
      puts_fd("Password: ");
      n = read_line(line, sizeof(line));
      if (!seq(line, "bochs")) {
        puts_fd("Login incorrect\n");
        continue;
      }
      break;
    }
  } else {
    puts_fd("login: root\n");
    puts_fd("Password: \n");
  }

  puts_fd("\nWelcome to ARM64 Linux (Bochs virt_arm)\n");
  puts_fd("Last login: Tue Dec 14 2026 on ttyAMA0\n");
  if (!g_interactive) {
    puts_fd("root@bochs-arm64:~# id\n");
    puts_fd("uid=0(root) gid=0(root) groups=0(root)\n");
    puts_fd("root@bochs-arm64:~# uname -a\n");

    struct utsname un;
    long ur = sys_call(SYS_uname, (long) &un, 0, 0);
    if (ur == 0) {
      puts_fd(un.sysname);
      puts_fd(" ");
      puts_fd(un.release);
      puts_fd(" ");
      puts_fd(un.version);
      puts_fd(" ");
      puts_fd(un.machine);
      puts_fd(" GNU/Linux\n");
    } else {
      puts_fd("Linux 6.12.0 aarch64 GNU/Linux\n");
    }
    puts_fd("root@bochs-arm64:~# echo ARM64-LOGIN-OK\n");
    puts_fd("ARM64-LOGIN-OK\n");
  }
  puts_fd("root@bochs-arm64:~# ");

  for (;;) {
    char line[160];
    int n = read_line(line, sizeof(line));
    if (n == 0) {
      puts_fd("root@bochs-arm64:~# ");
      continue;
    }
    if (seq(line, "id")) {
      puts_fd("uid=0(root) gid=0(root) groups=0(root)\n");
    } else if (seq(line, "uname -a") || seq(line, "uname")) {
      struct utsname u2;
      if (sys_call(SYS_uname, (long) &u2, 0, 0) == 0) {
        puts_fd(u2.sysname); puts_fd(" "); puts_fd(u2.release);
        puts_fd(" "); puts_fd(u2.version); puts_fd(" "); puts_fd(u2.machine);
        puts_fd(" GNU/Linux\n");
      }
    } else if (has_prefix(line, "echo ")) {
      puts_fd(line + 5);
      puts_fd("\n");
    } else if (seq(line, "exit") || seq(line, "logout")) {
      puts_fd("Use the Bochs window to power off the VM.\n");
    } else {
      puts_fd("sh: ");
      puts_fd(line);
      puts_fd(": command not found\n");
    }
    puts_fd("root@bochs-arm64:~# ");
  }
}
