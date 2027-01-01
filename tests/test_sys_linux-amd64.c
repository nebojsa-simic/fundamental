/*
 * Test-only raw-syscall seam support - Linux AMD64.
 *
 * Freestanding test binaries link no libc, but several platform seams use
 * POSIX scaffolding for fixtures, child processes, threads, directories and
 * loopback sockets. This unit implements the closed POSIX symbol surface the
 * seams need with raw x86-64 syscalls and static storage. Native OS headers
 * are used for ABI types and constants only.
 *
 * Lives under tests/ and is compiled only by Linux seam-suite build scripts;
 * it is never part of the library or the vendored tree.
 */

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

/* ---- Syscall layer ---- */

static inline long test_sys_raw(long n, long a1, long a2, long a3, long a4,
								long a5, long a6)
{
	long ret;
	register long r10 __asm__("r10") = a4;
	register long r8 __asm__("r8") = a5;
	register long r9 __asm__("r9") = a6;
	__asm__ __volatile__("syscall"
						 : "=a"(ret)
						 : "a"(n), "D"(a1), "S"(a2), "d"(a3), "r"(r10), "r"(r8),
						   "r"(r9)
						 : "rcx", "r11", "memory");
	return ret;
}

#define SYS_read 0
#define SYS_write 1
#define SYS_open 2
#define SYS_close 3
#define SYS_mmap 9
#define SYS_munmap 11
#define SYS_access 21
#define SYS_sched_yield 24
#define SYS_select 23
#define SYS_nanosleep 35
#define SYS_getpid 39
#define SYS_socket 41
#define SYS_accept 43
#define SYS_sendto 44
#define SYS_recvfrom 45
#define SYS_bind 49
#define SYS_listen 50
#define SYS_getsockname 51
#define SYS_setsockopt 54
#define SYS_clone 56
#define SYS_fork 57
#define SYS_execve 59
#define SYS_exit_thread 60
#define SYS_wait4 61
#define SYS_chdir 80
#define SYS_rename 82
#define SYS_mkdir 83
#define SYS_rmdir 84
#define SYS_unlink 87
#define SYS_symlink 88
#define SYS_readlink 89
#define SYS_chmod 90
#define SYS_fchmod 91
#define SYS_chown 92
#define SYS_umask 95
#define SYS_getuid 102
#define SYS_getgid 104
#define SYS_geteuid 107
#define SYS_getegid 108
#define SYS_mknod 133
#define SYS_futex 202
#define SYS_getdents64 217
#define SYS_exit_group 231
#define SYS_newfstatat 262

#ifndef AT_FDCWD
#define AT_FDCWD (-100)
#endif
#define AT_SYMLINK_NOFOLLOW 0x100
#define AT_EMPTY_PATH 0x1000

#define TEST_S_IFIFO 0010000
#define TEST_O_DIRECTORY 0200000
#define TEST_O_CLOEXEC 02000000

#define PROT_READ 0x1
#define PROT_WRITE 0x2
#define MAP_PRIVATE 0x02
#define MAP_ANONYMOUS 0x20

static int g_errno;

int *__errno_location(void)
{
	return &g_errno;
}

static long test_sys_result(long ret)
{
	if (ret < 0 && ret >= -4095) {
		g_errno = (int)(-ret);
		return -1;
	}
	return ret;
}

static void *test_sys_result_ptr(long ret)
{
	if (ret < 0 && ret >= -4095) {
		g_errno = (int)(-ret);
		return NULL;
	}
	return (void *)(uintptr_t)ret;
}

/* ---- File and filesystem calls ---- */

int open(const char *path, int flags, ...)
{
	mode_t mode = 0;
	if (flags & O_CREAT) {
		va_list args;
		va_start(args, flags);
		mode = (mode_t)va_arg(args, unsigned int);
		va_end(args);
	}
	return (int)test_sys_result(
		test_sys_raw(SYS_open, (long)path, (long)flags, (long)mode, 0, 0, 0));
}

int close(int fd)
{
	return (int)test_sys_result(
		test_sys_raw(SYS_close, (long)fd, 0, 0, 0, 0, 0));
}

ssize_t read(int fd, void *buffer, size_t count)
{
	return (ssize_t)test_sys_result(
		test_sys_raw(SYS_read, (long)fd, (long)buffer, (long)count, 0, 0, 0));
}

ssize_t write(int fd, const void *buffer, size_t count)
{
	return (ssize_t)test_sys_result(
		test_sys_raw(SYS_write, (long)fd, (long)buffer, (long)count, 0, 0, 0));
}

int unlink(const char *path)
{
	return (int)test_sys_result(
		test_sys_raw(SYS_unlink, (long)path, 0, 0, 0, 0, 0));
}

int rmdir(const char *path)
{
	return (int)test_sys_result(
		test_sys_raw(SYS_rmdir, (long)path, 0, 0, 0, 0, 0));
}

int mkdir(const char *path, mode_t mode)
{
	return (int)test_sys_result(
		test_sys_raw(SYS_mkdir, (long)path, (long)mode, 0, 0, 0, 0));
}

int rename(const char *oldpath, const char *newpath)
{
	return (int)test_sys_result(
		test_sys_raw(SYS_rename, (long)oldpath, (long)newpath, 0, 0, 0, 0));
}

int chdir(const char *path)
{
	return (int)test_sys_result(
		test_sys_raw(SYS_chdir, (long)path, 0, 0, 0, 0, 0));
}

int symlink(const char *target, const char *linkpath)
{
	return (int)test_sys_result(
		test_sys_raw(SYS_symlink, (long)target, (long)linkpath, 0, 0, 0, 0));
}

ssize_t readlink(const char *path, char *buffer, size_t bufsiz)
{
	return (ssize_t)test_sys_result(test_sys_raw(
		SYS_readlink, (long)path, (long)buffer, (long)bufsiz, 0, 0, 0));
}

int access(const char *path, int mode)
{
	return (int)test_sys_result(
		test_sys_raw(SYS_access, (long)path, (long)mode, 0, 0, 0, 0));
}

int chmod(const char *path, mode_t mode)
{
	return (int)test_sys_result(
		test_sys_raw(SYS_chmod, (long)path, (long)mode, 0, 0, 0, 0));
}

int fchmod(int fd, mode_t mode)
{
	return (int)test_sys_result(
		test_sys_raw(SYS_fchmod, (long)fd, (long)mode, 0, 0, 0, 0));
}

mode_t umask(mode_t mask)
{
	return (mode_t)test_sys_raw(SYS_umask, (long)mask, 0, 0, 0, 0, 0);
}

int chown(const char *path, uid_t owner, gid_t group)
{
	return (int)test_sys_result(
		test_sys_raw(SYS_chown, (long)path, (long)owner, (long)group, 0, 0, 0));
}

int mknod(const char *path, mode_t mode, dev_t dev)
{
	return (int)test_sys_result(
		test_sys_raw(SYS_mknod, (long)path, (long)mode, (long)dev, 0, 0, 0));
}

int mkfifo(const char *path, mode_t mode)
{
	return mknod(path, (mode_t)(mode | TEST_S_IFIFO), 0);
}

int stat(const char *path, struct stat *buffer)
{
	return (int)test_sys_result(test_sys_raw(
		SYS_newfstatat, AT_FDCWD, (long)path, (long)buffer, 0, 0, 0));
}

int lstat(const char *path, struct stat *buffer)
{
	return (int)test_sys_result(test_sys_raw(SYS_newfstatat, AT_FDCWD,
											 (long)path, (long)buffer,
											 AT_SYMLINK_NOFOLLOW, 0, 0));
}

int fstat(int fd, struct stat *buffer)
{
	return (int)test_sys_result(test_sys_raw(
		SYS_newfstatat, (long)fd, (long)"", (long)buffer, AT_EMPTY_PATH, 0, 0));
}

static unsigned long test_sys_counter;

char *mkdtemp(char *template_name)
{
	static const char alphabet[] = "abcdefghijklmnopqrstuvwxyz0123456789";
	size_t len = 0;
	if (template_name == NULL)
		return NULL;
	while (template_name[len] != '\0')
		len++;
	if (len < 6)
		return NULL;
	for (size_t i = len - 6; i < len; i++) {
		if (template_name[i] != 'X')
			return NULL;
	}
	for (unsigned attempt = 0; attempt < 10000u; attempt++) {
		unsigned long value = ((unsigned long)getpid() * 2654435761ul) ^
							  (++test_sys_counter * 2246822519ul) ^ attempt;
		for (size_t i = 0; i < 6; i++) {
			template_name[len - 6 + i] = alphabet[value % 36u];
			value /= 36u;
		}
		if (mkdir(template_name, 0700) == 0)
			return template_name;
		if (errno != EEXIST)
			return NULL;
	}
	errno = EEXIST;
	return NULL;
}

/* ---- Identity and process calls ---- */

pid_t getpid(void)
{
	return (pid_t)test_sys_raw(SYS_getpid, 0, 0, 0, 0, 0, 0);
}

uid_t getuid(void)
{
	return (uid_t)test_sys_raw(SYS_getuid, 0, 0, 0, 0, 0, 0);
}

uid_t geteuid(void)
{
	return (uid_t)test_sys_raw(SYS_geteuid, 0, 0, 0, 0, 0, 0);
}

gid_t getgid(void)
{
	return (gid_t)test_sys_raw(SYS_getgid, 0, 0, 0, 0, 0, 0);
}

gid_t getegid(void)
{
	return (gid_t)test_sys_raw(SYS_getegid, 0, 0, 0, 0, 0, 0);
}

pid_t fork(void)
{
	return (pid_t)test_sys_result(test_sys_raw(SYS_fork, 0, 0, 0, 0, 0, 0));
}

int execve(const char *pathname, char *const argv[], char *const envp[])
{
	return (int)test_sys_result(test_sys_raw(SYS_execve, (long)pathname,
											 (long)argv, (long)envp, 0, 0, 0));
}

pid_t waitpid(pid_t pid, int *status, int options)
{
	return (pid_t)test_sys_result(test_sys_raw(
		SYS_wait4, (long)pid, (long)status, (long)options, 0, 0, 0));
}

__attribute__((noreturn)) void _exit(int status)
{
	test_sys_raw(SYS_exit_group, (long)status, 0, 0, 0, 0, 0);
	for (;;)
		;
}

/* ---- Sleep ---- */

struct test_sys_timespec {
	long tv_sec;
	long tv_nsec;
};

int usleep(unsigned int usec)
{
	struct test_sys_timespec request;
	request.tv_sec = (long)(usec / 1000000u);
	request.tv_nsec = (long)((usec % 1000000u) * 1000u);
	long ret = test_sys_raw(SYS_nanosleep, (long)&request, 0, 0, 0, 0, 0);
	return (int)test_sys_result(ret);
}

/* ---- Memory mapping for thread stacks and TLS ---- */

static void *test_sys_map(size_t size)
{
	long ret = test_sys_raw(SYS_mmap, 0, (long)size, PROT_READ | PROT_WRITE,
							MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
	return test_sys_result_ptr(ret);
}

static void test_sys_unmap(void *address, size_t size)
{
	(void)test_sys_raw(SYS_munmap, (long)address, (long)size, 0, 0, 0, 0);
}

/* ---- Threads: clone + futex ---- */

#define TEST_THREAD_STACK_SIZE (256 * 1024)
#define TEST_THREAD_TLS_SIZE 4096
#define TEST_THREAD_SLOTS 64

#define FUTEX_WAIT 0
#define FUTEX_WAKE 1
#define FUTEX_PRIVATE_FLAG 128

#define TEST_THREAD_RUNNING 1

#define CLONE_VM 0x00000100
#define CLONE_FS 0x00000200
#define CLONE_FILES 0x00000400
#define CLONE_SIGHAND 0x00000800
#define CLONE_THREAD 0x00010000
#define CLONE_SYSVSEM 0x00040000
#define CLONE_SETTLS 0x00080000
#define CLONE_CHILD_CLEARTID 0x00200000

struct test_sys_thread {
	int in_use;
	int detached;
	int clear_tid;
	int tid;
	void *stack;
	void *tls;
	void *(*start_routine)(void *);
	void *argument;
	void *retval;
};

static struct test_sys_thread g_threads[TEST_THREAD_SLOTS];

static long test_sys_futex_wait(int *address, int value)
{
	return test_sys_raw(SYS_futex, (long)address, FUTEX_WAIT, (long)value, 0, 0,
						0);
}

static void test_sys_reap_detached(void)
{
	for (size_t i = 0; i < TEST_THREAD_SLOTS; i++) {
		struct test_sys_thread *state = &g_threads[i];
		if (!state->in_use || !state->detached)
			continue;
		if (__atomic_load_n(&state->clear_tid, __ATOMIC_ACQUIRE) != 0)
			continue;
		void *stack = state->stack;
		void *tls = state->tls;
		state->in_use = 0;
		state->detached = 0;
		state->clear_tid = 0;
		state->tid = 0;
		state->stack = NULL;
		state->tls = NULL;
		state->start_routine = NULL;
		state->argument = NULL;
		state->retval = NULL;
		test_sys_unmap(tls, TEST_THREAD_TLS_SIZE);
		test_sys_unmap(stack, TEST_THREAD_STACK_SIZE);
	}
}

static int test_sys_has_detached(void)
{
	for (size_t i = 0; i < TEST_THREAD_SLOTS; i++) {
		if (g_threads[i].in_use && g_threads[i].detached)
			return 1;
	}
	return 0;
}

static struct test_sys_thread *test_sys_find_free_slot(void)
{
	for (size_t i = 0; i < TEST_THREAD_SLOTS; i++) {
		if (!g_threads[i].in_use)
			return &g_threads[i];
	}
	return NULL;
}

static void *test_sys_thread_entry(void *argument)
{
	struct test_sys_thread *thread = (struct test_sys_thread *)argument;
	void *result = thread->start_routine(thread->argument);
	__atomic_store_n(&thread->retval, result, __ATOMIC_RELEASE);
	return result;
}

int pthread_create(pthread_t *thread, const pthread_attr_t *attr,
				   void *(*start_routine)(void *), void *argument)
{
	(void)attr;

	test_sys_reap_detached();
	struct test_sys_thread *state = test_sys_find_free_slot();
	if (state == NULL) {
		for (int attempt = 0;
			 attempt < 1024 && state == NULL && test_sys_has_detached();
			 attempt++) {
			(void)test_sys_raw(SYS_sched_yield, 0, 0, 0, 0, 0, 0);
			test_sys_reap_detached();
			state = test_sys_find_free_slot();
		}
	}
	if (state == NULL)
		return EAGAIN;

	void *stack = test_sys_map(TEST_THREAD_STACK_SIZE);
	void *tls = test_sys_map(TEST_THREAD_TLS_SIZE);
	if (stack == NULL || tls == NULL) {
		int saved = errno;
		if (stack != NULL)
			test_sys_unmap(stack, TEST_THREAD_STACK_SIZE);
		if (tls != NULL)
			test_sys_unmap(tls, TEST_THREAD_TLS_SIZE);
		return saved ? saved : ENOMEM;
	}

	state->in_use = 1;
	state->detached = 0;
	state->tid = 0;
	state->stack = stack;
	state->tls = tls;
	state->start_routine = start_routine;
	state->argument = argument;
	state->retval = NULL;
	__atomic_store_n(&state->clear_tid, TEST_THREAD_RUNNING, __ATOMIC_RELEASE);

	unsigned long flags = CLONE_VM | CLONE_FS | CLONE_FILES | CLONE_SIGHAND |
						  CLONE_THREAD | CLONE_SYSVSEM | CLONE_SETTLS |
						  CLONE_CHILD_CLEARTID;

	void *stack_top = (void *)((char *)stack + TEST_THREAD_STACK_SIZE);
	void **child_data = (void **)stack_top - 2;
	child_data[0] = (void *)test_sys_thread_entry;
	child_data[1] = state;

	long tid;
	__asm__ __volatile__(
		"mov %[nr], %%rax\n\t"
		"mov %[flags], %%rdi\n\t"
		"mov %[stack], %%rsi\n\t"
		"mov %[ptid], %%rdx\n\t"
		"mov %[ctid], %%r10\n\t"
		"mov %[tls], %%r8\n\t"
		"syscall\n\t"
		"test %%rax, %%rax\n\t"
		"jnz 1f\n\t"
		"movq 0(%%rsp), %%rax\n\t"
		"movq 8(%%rsp), %%rdi\n\t"
		"call *%%rax\n\t"
		"mov %[exit_nr], %%eax\n\t"
		"xor %%edi, %%edi\n\t"
		"syscall\n\t"
		"1:\n\t"
		"mov %%rax, %[ret]\n\t"
		: [ret] "=r"(tid)
		: [nr] "i"(SYS_clone), [flags] "r"(flags), [stack] "r"((long)child_data),
		  [ptid] "r"(0UL), [ctid] "r"((long)&state->clear_tid),
		  [tls] "r"((long)(uintptr_t)tls), [exit_nr] "i"(SYS_exit_thread)
		: "rax", "rdi", "rsi", "rdx", "r10", "r8", "rcx", "r11", "memory");

	if (tid < 0) {
		int error = (int)(-tid);
		g_errno = error;
		test_sys_unmap(stack, TEST_THREAD_STACK_SIZE);
		test_sys_unmap(tls, TEST_THREAD_TLS_SIZE);
		state->in_use = 0;
		state->clear_tid = 0;
		state->stack = NULL;
		state->tls = NULL;
		state->start_routine = NULL;
		state->argument = NULL;
		return error;
	}

	state->tid = (int)tid;
	*thread = (pthread_t)(uintptr_t)state;
	return 0;
}

int pthread_join(pthread_t thread, void **retval)
{
	struct test_sys_thread *state = (struct test_sys_thread *)(uintptr_t)thread;
	if (state == NULL || !state->in_use)
		return ESRCH;
	if (state->detached)
		return EINVAL;

	test_sys_reap_detached();
	int value = __atomic_load_n(&state->clear_tid, __ATOMIC_ACQUIRE);
	while (value != 0) {
		long ret = test_sys_futex_wait(&state->clear_tid, value);
		if (ret < 0) {
			int error = (int)(-ret);
			if (error != EAGAIN && error != EINTR)
				return error;
		}
		value = __atomic_load_n(&state->clear_tid, __ATOMIC_ACQUIRE);
	}
	void *result = __atomic_load_n(&state->retval, __ATOMIC_ACQUIRE);
	if (retval != NULL)
		*retval = result;

	void *stack = state->stack;
	void *tls = state->tls;
	state->in_use = 0;
	state->detached = 0;
	state->clear_tid = 0;
	state->tid = 0;
	state->stack = NULL;
	state->tls = NULL;
	state->start_routine = NULL;
	state->argument = NULL;
	state->retval = NULL;
	test_sys_unmap(tls, TEST_THREAD_TLS_SIZE);
	test_sys_unmap(stack, TEST_THREAD_STACK_SIZE);
	return 0;
}

int pthread_detach(pthread_t thread)
{
	struct test_sys_thread *state = (struct test_sys_thread *)(uintptr_t)thread;
	if (state == NULL || !state->in_use)
		return ESRCH;
	state->detached = 1;
	test_sys_reap_detached();
	return 0;
}

/* ---- Directories: getdents64 ---- */

#define TEST_DIR_SLOTS 16
#define TEST_DIR_BUFFER_SIZE 4096

struct test_sys_linux_dirent64 {
	uint64_t d_ino;
	int64_t d_off;
	unsigned short d_reclen;
	unsigned char d_type;
	char d_name[];
};

struct test_sys_dir {
	int used;
	int fd;
	int buffer_length;
	int buffer_offset;
	unsigned char buffer[TEST_DIR_BUFFER_SIZE];
	struct dirent entry;
};

static struct test_sys_dir g_dirs[TEST_DIR_SLOTS];

DIR *opendir(const char *name)
{
	int fd = (int)test_sys_result(test_sys_raw(
		SYS_open, (long)name,
		(long)(O_RDONLY | TEST_O_DIRECTORY | TEST_O_CLOEXEC), 0, 0, 0, 0));
	if (fd < 0)
		return NULL;
	for (size_t i = 0; i < TEST_DIR_SLOTS; i++) {
		if (!g_dirs[i].used) {
			g_dirs[i].used = 1;
			g_dirs[i].fd = fd;
			g_dirs[i].buffer_length = 0;
			g_dirs[i].buffer_offset = 0;
			return (DIR *)&g_dirs[i];
		}
	}
	close(fd);
	errno = EMFILE;
	return NULL;
}

struct dirent *readdir(DIR *dir)
{
	struct test_sys_dir *state = (struct test_sys_dir *)dir;
	if (state == NULL || !state->used) {
		errno = EBADF;
		return NULL;
	}
	for (;;) {
		if (state->buffer_offset >= state->buffer_length) {
			long n = test_sys_result(test_sys_raw(
				SYS_getdents64, (long)state->fd, (long)state->buffer,
				TEST_DIR_BUFFER_SIZE, 0, 0, 0));
			if (n <= 0)
				return NULL;
			state->buffer_length = (int)n;
			state->buffer_offset = 0;
		}
		struct test_sys_linux_dirent64 *entry =
			(struct test_sys_linux_dirent64 *)(void *)(state->buffer +
													   state->buffer_offset);
		if (entry->d_reclen == 0)
			return NULL;
		state->buffer_offset += entry->d_reclen;
		if (entry->d_ino == 0)
			continue;

		state->entry.d_ino = (ino_t)entry->d_ino;
		state->entry.d_off = (off_t)entry->d_off;
		state->entry.d_reclen = entry->d_reclen;
		state->entry.d_type = entry->d_type;
		size_t i = 0;
		while (i + 1 < sizeof(state->entry.d_name) &&
			   entry->d_name[i] != '\0') {
			state->entry.d_name[i] = entry->d_name[i];
			i++;
		}
		state->entry.d_name[i] = '\0';
		return &state->entry;
	}
}

int closedir(DIR *dir)
{
	struct test_sys_dir *state = (struct test_sys_dir *)dir;
	if (state == NULL || !state->used) {
		errno = EBADF;
		return -1;
	}
	int result = close(state->fd);
	state->used = 0;
	state->fd = -1;
	return result;
}

/* ---- Sockets, select and byte order ---- */

int socket(int domain, int type, int protocol)
{
	return (int)test_sys_result(test_sys_raw(
		SYS_socket, (long)domain, (long)type, (long)protocol, 0, 0, 0));
}

int bind(int fd, const struct sockaddr *address, socklen_t length)
{
	return (int)test_sys_result(
		test_sys_raw(SYS_bind, (long)fd, (long)address, (long)length, 0, 0, 0));
}

int listen(int fd, int backlog)
{
	return (int)test_sys_result(
		test_sys_raw(SYS_listen, (long)fd, (long)backlog, 0, 0, 0, 0));
}

int accept(int fd, struct sockaddr *address, socklen_t *length)
{
	return (int)test_sys_result(test_sys_raw(
		SYS_accept, (long)fd, (long)address, (long)length, 0, 0, 0));
}

int getsockname(int fd, struct sockaddr *address, socklen_t *length)
{
	return (int)test_sys_result(test_sys_raw(
		SYS_getsockname, (long)fd, (long)address, (long)length, 0, 0, 0));
}

int setsockopt(int fd, int level, int option, const void *value,
			   socklen_t length)
{
	return (int)test_sys_result(test_sys_raw(SYS_setsockopt, (long)fd,
											 (long)level, (long)option,
											 (long)value, (long)length, 0));
}

ssize_t recvfrom(int fd, void *buffer, size_t length, int flags,
				 struct sockaddr *address, socklen_t *address_length)
{
	return (ssize_t)test_sys_result(
		test_sys_raw(SYS_recvfrom, (long)fd, (long)buffer, (long)length,
					 (long)flags, (long)address, (long)address_length));
}

ssize_t recv(int fd, void *buffer, size_t length, int flags)
{
	return (ssize_t)test_sys_result(test_sys_raw(
		SYS_recvfrom, (long)fd, (long)buffer, (long)length, (long)flags, 0, 0));
}

ssize_t sendto(int fd, const void *buffer, size_t length, int flags,
			   const struct sockaddr *address, socklen_t address_length)
{
	return (ssize_t)test_sys_result(
		test_sys_raw(SYS_sendto, (long)fd, (long)buffer, (long)length,
					 (long)flags, (long)address, (long)address_length));
}

ssize_t send(int fd, const void *buffer, size_t length, int flags)
{
	return (ssize_t)test_sys_result(test_sys_raw(
		SYS_sendto, (long)fd, (long)buffer, (long)length, (long)flags, 0, 0));
}

int select(int nfds, fd_set *readfds, fd_set *writefds, fd_set *exceptfds,
		   struct timeval *timeout)
{
	return (int)test_sys_result(
		test_sys_raw(SYS_select, (long)nfds, (long)readfds, (long)writefds,
					 (long)exceptfds, (long)timeout, 0));
}

uint16_t htons(uint16_t value)
{
	return (uint16_t)((value << 8) | (value >> 8));
}

uint16_t ntohs(uint16_t value)
{
	return htons(value);
}

uint32_t htonl(uint32_t value)
{
	return ((value & 0x000000ffu) << 24) | ((value & 0x0000ff00u) << 8) |
		   ((value & 0x00ff0000u) >> 8) | ((value & 0xff000000u) >> 24);
}

uint32_t ntohl(uint32_t value)
{
	return htonl(value);
}
