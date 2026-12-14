/* The few declarations of libSystem that coreaudiod needs (it is built with clang and ld64.lld, with no header of Apple's, like the other daemons here).  BSD-2-Clause. */
#ifndef PEAR_COREAUDIOD_MACH_H
#define PEAR_COREAUDIOD_MACH_H
typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef unsigned long u64;
typedef __builtin_va_list va_list;
#define va_start(a, l) __builtin_va_start(a, l)
#define va_end(a) __builtin_va_end(a)

extern u32 bootstrap_port, mach_task_self_;
extern int bootstrap_check_in(u32 bp, const char *name, u32 *port);
extern int mach_msg(void *msg, int opt, u32 ssz, u32 rsz, u32 rname, u32 timeout, u32 notify);
extern int mach_port_allocate(u32 task, u32 right, u32 *name);
extern int mach_port_insert_right(u32 task, u32 name, u32 poly, u32 how);
extern int mach_port_insert_member(u32 task, u32 name, u32 pset);
extern int mach_port_deallocate(u32 task, u32 name);
extern int mach_port_type(u32 task, u32 name, u32 *type);
extern int vm_allocate(u32 task, u64 *addr, u64 size, int flags);
extern int vm_deallocate(u32 task, u64 addr, u64 size);
extern int mach_make_memory_entry_64(u32 task, u64 *size, u64 offset, int prot, u32 *handle, u32 parent);
extern int semaphore_signal(u32 sem);
extern int semaphore_timedwait(u32 sem, u64 timespec);		/* mach_timespec_t {u32 sec; int nsec} passed by value */
extern u64 mach_absolute_time(void);
extern int mach_wait_until(u64 deadline);

extern long write(int fd, const void *buf, unsigned long n);
extern int open(const char *path, int flags, ...);
extern long read(int fd, void *buf, unsigned long n);
extern int close(int fd);
extern int ioctl(int fd, unsigned long req, ...);
extern int vsnprintf(char *s, unsigned long n, const char *fmt, va_list ap);
extern int snprintf(char *s, unsigned long n, const char *fmt, ...);
extern void *memcpy(void *d, const void *s, unsigned long n);
extern int memcmp(const void *a, const void *b, unsigned long n);
extern void *memset(void *d, int c, unsigned long n);
extern int strcmp(const char *a, const char *b);
extern unsigned long strlen(const char *s);
extern char *getenv(const char *name);
extern void exit(int);
typedef struct pthread_opaque *pthread_t;
extern int pthread_create(pthread_t *t, const void *attr, void *(*fn)(void *), void *arg);
extern int pthread_detach(pthread_t t);
extern pthread_t pthread_self(void);
extern u32 pthread_mach_thread_np(pthread_t t);
extern int thread_policy_set(u32 thread, u32 flavor, u32 *info, u32 count);
typedef struct { long sig; char opaque[56]; } pthread_mutex_t;
extern int pthread_mutex_init(pthread_mutex_t *m, const void *attr);
extern int pthread_mutex_lock(pthread_mutex_t *m);
extern int pthread_mutex_unlock(pthread_mutex_t *m);

void logf_(const char *fmt, ...);
extern int log_requests;

#define FOURCC(a, b, c, d) ((u32)(a) << 24 | (u32)(b) << 16 | (u32)(c) << 8 | (u32)(d))
#endif
