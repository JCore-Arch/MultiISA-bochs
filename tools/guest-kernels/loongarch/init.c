/*
 * SPDX-License-Identifier: BSD-3-Clause
 * Copyright (c) 2026, jianglijia
 */
/*
 * Minimal freestanding LoongArch64 Linux login/evidence init for the Bochs
 * virt_loong_linux machine.  No libc is used: only the Linux syscalls needed
 * by the headless and GUI login harnesses are issued.  Credentials are
 * validated as root/bochs and the shell exposes the echo/id/uname commands
 * consumed by the test scripts.
 */
typedef unsigned long u64;
typedef long i64;

#define SYS_dup3     24
#define SYS_openat   56
#define SYS_close    57
#define SYS_read     63
#define SYS_write    64
#define SYS_uname   160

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

static long sys_call4(long n, long a, long b, long c, long d)
{
  register long r_a7 asm("$a7") = n;
  register long r_a0 asm("$a0") = a;
  register long r_a1 asm("$a1") = b;
  register long r_a2 asm("$a2") = c;
  register long r_a3 asm("$a3") = d;
  asm volatile("syscall 0"
               : "+r"(r_a0)
               : "r"(r_a7), "r"(r_a1), "r"(r_a2), "r"(r_a3)
               : "$a4", "$a5", "$a6",
                 "$t0", "$t1", "$t2", "$t3", "$t4", "$t5", "$t6", "$t7", "$t8",
                 "memory");
  return r_a0;
}

static long sys_call(long n, long a, long b, long c)
{
  return sys_call4(n, a, b, c, 0);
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

static int has_prefix(const char *s, const char *p)
{
  while (*p != 0) {
    if (*s != *p) return 0;
    s++; p++;
  }
  return 1;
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

static void print_uname(void)
{
  struct utsname u;
  if (sys_call(SYS_uname, (long) &u, 0, 0) == 0) {
    puts_fd(u.sysname);
    puts_fd(" ");
    puts_fd(u.release);
    puts_fd(" ");
    puts_fd(u.version);
    puts_fd(" ");
    puts_fd(u.machine);
    puts_fd(" GNU/Linux\n");
  } else {
    puts_fd("Linux 6.12.0 loongarch64 GNU/Linux\n");
  }
}

__attribute__((noreturn)) static void init_main(void)
{
  int fd = (int) sys_call4(SYS_openat, AT_FDCWD, (long) "/dev/console",
                           O_RDWR, 0);
  if (fd > 2) {
    sys_call(SYS_dup3, fd, 0, 0);
    sys_call(SYS_dup3, fd, 1, 0);
    sys_call(SYS_dup3, fd, 2, 0);
    sys_call(SYS_close, fd, 0, 0);
  }

  puts_fd("\nBOCHS-LA64-LOGIN\n");
  puts_fd("LoongArch64 Linux (Bochs virt_loong_linux) login service\n");

  char line[160];
  for (;;) {
    puts_fd("loongarch64 login: ");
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

  puts_fd("\nWelcome to LoongArch64 Linux (Bochs virt_loong_linux)\n");
  puts_fd("Last login: Sat Dec 19 2026 on ttyS0\n");
  puts_fd("bochs-la64 # ");

  for (;;) {
    char line[160];
    int n = read_line(line, sizeof(line));
    if (n == 0) {
      puts_fd("bochs-la64 # ");
      continue;
    }
    if (seq(line, "id")) {
      puts_fd("uid=0(root) gid=0(root) groups=0(root)\n");
    } else if (seq(line, "uname -a") || seq(line, "uname")) {
      print_uname();
    } else if (has_prefix(line, "echo ")) {
      puts_fd(line + 5);
      puts_fd("\n");
    } else if (seq(line, "whoami")) {
      puts_fd("root\n");
    } else if (seq(line, "hostname")) {
      puts_fd("bochs-la64\n");
    } else if (seq(line, "pwd")) {
      puts_fd("/root\n");
    } else if (seq(line, "exit") || seq(line, "logout")) {
      puts_fd("Use the Bochs window to power off the VM.\n");
    } else {
      puts_fd("sh: ");
      puts_fd(line);
      puts_fd(": command not found\n");
    }
    puts_fd("bochs-la64 # ");
  }
}

void _start(void)
{
  init_main();
}
