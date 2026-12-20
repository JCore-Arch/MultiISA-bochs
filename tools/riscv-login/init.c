/*
 * SPDX-License-Identifier: BSD-3-Clause
 * Copyright (c) 2026, jianglijia
 */
/*
 * Minimal freestanding RISC-V64 /init for the Bochs virt_riscv Debian image.
 *
 * The Debian riscv64 generic kernel is booted through OpenSBI fw_jump with
 * our own initramfs; virtio-mmio, virtio-blk and ext4 are modules, so the
 * loader mounts devtmpfs, loads the modules in dependency order, mounts the
 * ext4 root partition read-only under /root, moves the virtual filesystems
 * into it, chroots to /root and hands over to the real /sbin/init.
 */
typedef unsigned long u64;
typedef long i64;
typedef unsigned char u8;

#define SYS_dup3        24
#define SYS_mkdirat     34
#define SYS_mount       40
#define SYS_chdir       49
#define SYS_chroot      51
#define SYS_openat      56
#define SYS_close       57
#define SYS_read        63
#define SYS_write       64
#define SYS_exit        93
#define SYS_init_module 105
#define SYS_execve      221
#define SYS_finit_module 273

#define AT_FDCWD       (-100)
#define O_RDONLY       0
#define O_RDWR         2

#define MS_RDONLY      0x0001
#define MS_MOVE        0x2000

static long sys_call6(long n, long a0, long a1, long a2, long a3, long a4,
                      long a5)
{
  register long r_a0 asm("a0") = a0;
  register long r_a1 asm("a1") = a1;
  register long r_a2 asm("a2") = a2;
  register long r_a3 asm("a3") = a3;
  register long r_a4 asm("a4") = a4;
  register long r_a5 asm("a5") = a5;
  register long r_a7 asm("a7") = n;
  asm volatile("ecall"
               : "+r"(r_a0)
               : "r"(r_a1), "r"(r_a2), "r"(r_a3), "r"(r_a4), "r"(r_a5),
                 "r"(r_a7)
               : "memory");
  return r_a0;
}

static long sys_call(long n, long a0, long a1, long a2)
{
  return sys_call6(n, a0, a1, a2, 0, 0, 0);
}

static u64 slen(const char *s)
{
  u64 n = 0;
  while (s[n] != 0) n++;
  return n;
}

static void puts_fd(const char *s)
{
  sys_call(SYS_write, 1, (long) s, (long) slen(s));
}

static void put_u64(u64 v)
{
  char buf[24];
  int i = 24;
  if (v == 0) {
    puts_fd("0");
    return;
  }
  while (v != 0) {
    buf[--i] = (char) ('0' + (v % 10));
    v /= 10;
  }
  sys_call(SYS_write, 1, (long) (buf + i), 24 - i);
}

static void make_dir(const char *path)
{
  sys_call6(SYS_mkdirat, AT_FDCWD, (long) path, 0755, 0, 0, 0);
}

struct module_entry {
  const char *path;
  const char *alt;
};

static const struct module_entry modules[] = {
  { "/lib/modules/virtio.ko", 0 },
  { "/lib/modules/virtio_ring.ko", 0 },
  { "/lib/modules/virtio_mmio.ko", 0 },
  { "/lib/modules/virtio-rng.ko", "/lib/modules/virtio_rng.ko" },
  { "/lib/modules/virtio_blk.ko", 0 },
  { "/lib/modules/crc16.ko", 0 },
  { "/lib/modules/crc32c_generic.ko", 0 },
  { "/lib/modules/mbcache.ko", 0 },
  { "/lib/modules/jbd2.ko", 0 },
  { "/lib/modules/ext4.ko", 0 },
};

static u8 module_image[16 * 1024 * 1024];

static long load_module(const char *path)
{
  long fd = sys_call6(SYS_openat, AT_FDCWD, (long) path, O_RDONLY, 0, 0, 0);
  if (fd < 0) return fd;
  long fr = sys_call6(SYS_finit_module, fd, (long) "", 0, 0, 0, 0);
  if (fr == 0) {
    sys_call(SYS_close, fd, 0, 0);
    return 0;
  }
  sys_call(SYS_close, fd, 0, 0);

  fd = sys_call6(SYS_openat, AT_FDCWD, (long) path, O_RDONLY, 0, 0, 0);
  if (fd < 0) return fd;
  u64 total = 0;
  for (;;) {
    if (total >= sizeof(module_image)) {
      sys_call(SYS_close, fd, 0, 0);
      return -1;
    }
    long n = sys_call(SYS_read, fd, (long) (module_image + total),
                      (long) (sizeof(module_image) - total));
    if (n < 0) {
      sys_call(SYS_close, fd, 0, 0);
      return n;
    }
    if (n == 0) break;
    total += (u64) n;
  }
  sys_call(SYS_close, fd, 0, 0);
  if (total == 0) return -1;
  return sys_call6(SYS_init_module, (long) module_image, (long) total,
                   (long) "", 0, 0, 0);
}

static long load_first_available(const char *path, const char *alt)
{
  long fd = sys_call6(SYS_openat, AT_FDCWD, (long) path, O_RDONLY, 0, 0, 0);
  if (fd >= 0) {
    sys_call(SYS_close, fd, 0, 0);
    return load_module(path);
  }
  if (alt != 0) {
    fd = sys_call6(SYS_openat, AT_FDCWD, (long) alt, O_RDONLY, 0, 0, 0);
    if (fd >= 0) {
      sys_call(SYS_close, fd, 0, 0);
      return load_module(alt);
    }
  }
  return -2;
}

static void wait_for_root(void)
{
  for (int i = 0; i < 5000; i++) {
    long fd = sys_call6(SYS_openat, AT_FDCWD, (long) "/dev/vda1", O_RDONLY,
                        0, 0, 0);
    if (fd >= 0) {
      sys_call(SYS_close, fd, 0, 0);
      return;
    }
  }
}

static void setup_console(void)
{
  long cfd = sys_call6(SYS_openat, AT_FDCWD, (long) "/dev/console", O_RDWR,
                       0, 0, 0);
  if (cfd < 0) return;
  if (cfd != 0) sys_call(SYS_dup3, cfd, 0, 0);
  sys_call(SYS_dup3, cfd, 1, 0);
  sys_call(SYS_dup3, cfd, 2, 0);
}

static void move_mount(const char *from, const char *to)
{
  make_dir(to);
  long r = sys_call6(SYS_mount, (long) from, (long) to, 0, MS_MOVE, 0, 0);
  puts_fd("RISCV_INIT: MS_MOVE ");
  puts_fd(from);
  puts_fd(" -> ");
  puts_fd(to);
  puts_fd(" rc=");
  put_u64((u64) r);
  puts_fd("\r\n");
}

static void run_init(void)
{
  make_dir("/proc");
  make_dir("/sys");
  make_dir("/dev");
  make_dir("/root");

  sys_call6(SYS_mount, (long) "proc", (long) "/proc", (long) "proc", 0, 0, 0);
  sys_call6(SYS_mount, (long) "sysfs", (long) "/sys", (long) "sysfs", 0, 0, 0);
  sys_call6(SYS_mount, (long) "devtmpfs", (long) "/dev", (long) "devtmpfs",
            0, 0, 0);

  setup_console();
  puts_fd("RISCV_INIT: console ready\r\n");

  for (unsigned i = 0; i < sizeof(modules) / sizeof(modules[0]); i++) {
    long r = load_first_available(modules[i].path, modules[i].alt);
    if (r == -2) {
      puts_fd("RISCV_INIT: skip missing ");
      puts_fd(modules[i].path);
      puts_fd("\r\n");
      continue;
    }
    puts_fd("RISCV_INIT: init_module ");
    puts_fd(modules[i].path);
    if (r != 0) {
      puts_fd(" failed rc=");
      put_u64((u64) r);
    }
    puts_fd("\r\n");
  }

  wait_for_root();
  long r = sys_call6(SYS_mount, (long) "/dev/vda1", (long) "/root",
                     (long) "ext4", MS_RDONLY, 0, 0);
  puts_fd("RISCV_INIT: mount /dev/vda1 -> /root rc=");
  put_u64((u64) r);
  puts_fd("\r\n");

  move_mount("/proc", "/root/proc");
  move_mount("/sys", "/root/sys");
  move_mount("/dev", "/root/dev");

  sys_call(SYS_chdir, (long) "/root", 0, 0);
  sys_call(SYS_chroot, (long) ".", 0, 0);
  sys_call(SYS_chdir, (long) "/", 0, 0);

  static const char *const argv[] = { "/sbin/init", 0 };
  static const char *const envp[] = {
    "HOME=/", "TERM=linux", "PATH=/sbin:/bin:/usr/sbin:/usr/bin", 0
  };
  sys_call(SYS_execve, (long) "/sbin/init", (long) argv, (long) envp);
  puts_fd("RISCV_INIT: execve /sbin/init failed\r\n");
  sys_call(SYS_exit, 1, 0, 0);
  for (;;) { }
}

void _start(void)
{
  run_init();
}
