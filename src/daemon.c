#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pwd.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/signalfd.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "auth.h"
#include "cli.h"
#include "console.h"
#include "proto.h"
#include "serve.h"
#include "session.h"
#include "sock.h"

#define SOCKET_PATH "/run/tundra-icegate/icegate.sock"
#define STATE_DIR "/var/lib/tundra-icegate"
#define GREETER_USER "tundra-icegate"
#define PAM_USER "tundra-icegate"
#define PAM_GREETER "tundra-icegate-greeter"
#define BOREALIS "/usr/bin/tundra-borealis"
#define SCREEN "/usr/libexec/tundra-icegate/screen"
#define TTY "/dev/tty1"
#define THEME "/etc/tundra/theme"
#define FILE_MAX (1 << 20)
#define DEATHS 3
#define DEATH_WINDOW_MS 10000

static struct serve s;
static pid_t greeter_pid, session_pid;
static long long deaths[DEATHS], restart_at;
static char state_last[512];

static const char *setting(const char *name, const char *fallback) {
#ifdef ICEGATE_TEST
	const char *v = getenv(name);
	if (v)
		return v;
#else
	(void)name;
#endif
	return fallback;
}

static long long now_ms(void) {
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (long long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

static char *slurp(const char *path, size_t *len) {
	int fd = open(path, O_RDONLY | O_CLOEXEC);
	char *buf = fd < 0 ? NULL : malloc(FILE_MAX);
	*len = 0;
	while (buf && *len < FILE_MAX) {
		ssize_t k = read(fd, buf + *len, FILE_MAX - *len);
		if (k < 0 && errno == EINTR)
			continue;
		if (k <= 0)
			break;
		*len += (size_t)k;
	}
	if (fd >= 0)
		close(fd);
	return buf;
}

static void load_users(void) {
	size_t pl, sl;
	char *pw = slurp("/etc/passwd", &pl), *sh = slurp("/etc/shells", &sl);
	s.nusers = pw && sh ? users_human(pw, pl, sh, sl, s.users, USERS_MAX) : 0;
	free(pw);
	free(sh);
}

static void load_last(void) {
	size_t n;
	char *buf = slurp(state_last, &n);
	s.last[0] = '\0';
	if (buf) {
		while (n && (buf[n - 1] == '\n' || buf[n - 1] == ' '))
			n--;
		if (users_name_ok(buf, n)) {
			memcpy(s.last, buf, n);
			s.last[n] = '\0';
		}
	}
	free(buf);
}

static void save_last(const char *dir) {
	char tmp[600];
	snprintf(tmp, sizeof(tmp), "%s/last.new", dir);
	mkdir(dir, 0755);
	int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
	if (fd < 0 || dprintf(fd, "%s\n", s.last) < 0 || fsync(fd) < 0 ||
	    close(fd) < 0 || rename(tmp, state_last) < 0)
		perror("icegate last user error");
}

static void blank(void) {
	const char *tty = setting("ICEGATE_TTY", TTY);
	char seq[64];
	size_t n;
	if (!*tty)
		return;
	char *theme = slurp(setting("ICEGATE_THEME", THEME), &n);
	int len = console_blank(console_background(theme, theme ? n : 0, 0), seq,
	                        sizeof(seq));
	free(theme);
	int fd = open(tty, O_WRONLY | O_NOCTTY | O_CLOEXEC);
	if (fd < 0)
		return;
	if (len > 0 && write(fd, seq, (size_t)len) < 0)
		perror("tundra-icegate console error");
	close(fd);
}

static void start_greeter(void) {
	static char *argv[] = {BOREALIS, "--entry", SCREEN, "login", NULL};
	static char *test_argv[2];
	const char *cmd = setting("ICEGATE_GREETER", NULL);
	const char *tty = setting("ICEGATE_TTY", TTY);
	s.phase = PHASE_GREETER;
	blank();
	load_users();
	load_last();
	test_argv[0] = (char *)cmd;
	struct session_spec spec = {
	    PAM_GREETER,  setting("ICEGATE_GREETER_USER", GREETER_USER),
	    "greeter",    *tty ? tty : NULL,
	    *tty ? 1 : 0, cmd ? test_argv : argv};
	greeter_pid = session_start(&spec);
}

static void start_session(void) {
	static char *argv[] = {BOREALIS, NULL};
	static char *test_argv[2];
	const char *cmd = setting("ICEGATE_SESSION", NULL);
	const char *tty = setting("ICEGATE_TTY", TTY);
	test_argv[0] = (char *)cmd;
	blank();
	struct session_spec spec = {PAM_USER,     s.users[s.session].name,
	                            "user",       *tty ? tty : NULL,
	                            *tty ? 1 : 0, cmd ? test_argv : argv};
	session_pid = session_start(&spec);
}

static void handle(int fd, const char *dir) {
	unsigned uid;
	char line[PROTO_LINE_MAX + 2];
	struct request r;
	long n;
	if (sock_peer(fd, &uid) < 0 ||
	    (n = sock_line(fd, line, sizeof(line), 2000)) < 0) {
		close(fd);
		return;
	}
	proto_parse(line, (size_t)n, &r);
	explicit_bzero(line, sizeof(line));
	struct step st = serve_ask(&s, &r, uid, now_ms());
	if (st.v == V_AUTH) {
		int ok = auth_check(PAM_USER, s.users[st.user].name, r.pass) == 0;
		st = serve_done(&s, &r, st.user, ok, now_ms());
		if (st.start) {
			save_last(dir);
			blank();
		}
	}
	explicit_bzero(&r, sizeof(r));
	sock_reply(fd, st.reply);
	close(fd);
}

static void greeter_died(void) {
	long long now = now_ms();
	memmove(deaths, deaths + 1, sizeof(deaths) - sizeof(*deaths));
	deaths[DEATHS - 1] = now;
	if (deaths[0] && now - deaths[0] < DEATH_WINDOW_MS) {
		fprintf(stderr, "tundra-icegate: the login screen keeps dying\n");
		restart_at = now + DEATH_WINDOW_MS;
	} else {
		start_greeter();
	}
}

static void reap(void) {
	int status;
	pid_t pid;
	while ((pid = waitpid(-1, &status, WNOHANG)) > 0) {
		if (pid == greeter_pid) {
			greeter_pid = 0;
			if (s.phase == PHASE_SESSION && !session_pid)
				start_session();
			else
				greeter_died();
		} else if (pid == session_pid) {
			session_pid = 0;
			start_greeter();
		}
	}
}

static int run(void) {
	const char *path = setting("ICEGATE_SOCKET", SOCKET_PATH);
	const char *dir = setting("ICEGATE_STATE", STATE_DIR);
	struct passwd *g = getpwnam(setting("ICEGATE_GREETER_USER", GREETER_USER));
	if (geteuid() != 0) {
		fprintf(stderr, "tundra-icegate: it runs as root\n");
		return 1;
	}
	if (!g) {
		fprintf(stderr, "tundra-icegate: no user %s\n", GREETER_USER);
		return 1;
	}
	s.greeter = (unsigned)g->pw_uid;
	snprintf(state_last, sizeof(state_last), "%s/last", dir);
	sigset_t set;
	sigemptyset(&set);
	sigaddset(&set, SIGCHLD);
	sigaddset(&set, SIGTERM);
	sigaddset(&set, SIGINT);
	sigaddset(&set, SIGHUP);
	sigprocmask(SIG_BLOCK, &set, NULL);
	int sfd = signalfd(-1, &set, SFD_CLOEXEC);
	int lfd = sock_listen(path);
	if (sfd < 0 || lfd < 0) {
		perror("tundra-icegate socket error");
		return 1;
	}
	start_greeter();
	for (;;) {
		struct pollfd p[2] = {{lfd, POLLIN, 0}, {sfd, POLLIN, 0}};
		long long wait = restart_at ? restart_at - now_ms() : -1;
		int r = poll(p, 2, restart_at ? (wait > 0 ? (int)wait : 0) : -1);
		if (r < 0 && errno != EINTR)
			return 1;
		if (restart_at && now_ms() >= restart_at) {
			restart_at = 0;
			start_greeter();
		}
		if (p[0].revents & POLLIN) {
			int fd = accept4(lfd, NULL, NULL, SOCK_CLOEXEC);
			if (fd >= 0)
				handle(fd, dir);
		}
		if (p[1].revents & POLLIN) {
			struct signalfd_siginfo si;
			if (read(sfd, &si, sizeof(si)) != sizeof(si))
				continue;
			if (si.ssi_signo == SIGCHLD) {
				reap();
				continue;
			}
			if (greeter_pid)
				kill(greeter_pid, SIGTERM);
			if (session_pid)
				kill(session_pid, SIGTERM);
			unlink(path);
			return 0;
		}
	}
}

int main(int argc, char **argv) {
	switch (cli_daemon(argc, argv)) {
	case CLI_VERSION:
		printf("tundra-icegate %s\n", TUNDRA_ICEGATE_VERSION);
		return 0;
	case CLI_HELP:
		cli_daemon_usage(stdout);
		return 0;
	case CLI_RUN:
		return run();
	default:
		cli_daemon_usage(stderr);
		return 2;
	}
}
