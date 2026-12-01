#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <pwd.h>
#include <security/pam_appl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <unistd.h>

#include "session.h"

#define ENV_MAX 128

static volatile sig_atomic_t child;

static void forward(int sig) {
	if (child > 0)
		kill(child, sig);
}

static int silent(int n, const struct pam_message **msg,
                  struct pam_response **resp, void *data) {
	(void)msg, (void)data;
	*resp = calloc((size_t)n, sizeof(**resp));
	return *resp ? PAM_SUCCESS : PAM_BUF_ERR;
}

static void put(pam_handle_t *h, const char *name, const char *value) {
	char buf[256];
	snprintf(buf, sizeof(buf), "%s=%s", name, value);
	pam_putenv(h, buf);
}

static void plain_signals(void) {
	sigset_t none;
	sigemptyset(&none);
	for (int s = 1; s < NSIG; s++)
		signal(s, SIG_DFL);
	sigprocmask(SIG_SETMASK, &none, NULL);
}

static void become(const struct session_spec *s, const struct passwd *pw,
                   pam_handle_t *h) {
	plain_signals();
	setsid();
	if (s->tty) {
		int fd = open(s->tty, O_RDWR | O_NOCTTY);
		if (fd < 0 || ioctl(fd, TIOCSCTTY, 1) < 0)
			_exit(1);
		for (int i = 0; i < 3; i++)
			dup2(fd, i);
		if (fd > 2)
			close(fd);
	}
	if (initgroups(pw->pw_name, pw->pw_gid) < 0 || setgid(pw->pw_gid) < 0 ||
	    setuid(pw->pw_uid) < 0 || (pw->pw_uid && setuid(0) == 0))
		_exit(1);
	if (chdir(pw->pw_dir) < 0 && chdir("/") < 0)
		_exit(1);
	char *env[ENV_MAX + 8], **pe = pam_getenvlist(h);
	int n = 0;
	static char home[512], user[128], logname[128], shell[256];
	snprintf(home, sizeof(home), "HOME=%s", pw->pw_dir);
	snprintf(user, sizeof(user), "USER=%s", pw->pw_name);
	snprintf(logname, sizeof(logname), "LOGNAME=%s", pw->pw_name);
	snprintf(shell, sizeof(shell), "SHELL=%s", pw->pw_shell);
	env[n++] = home, env[n++] = user, env[n++] = logname, env[n++] = shell;
	env[n++] = "PATH=/usr/local/bin:/usr/bin";
	for (int i = 0; pe && pe[i] && n < ENV_MAX; i++)
		env[n++] = pe[i];
	env[n] = NULL;
	execve(s->argv[0], s->argv, env);
	_exit(1);
}

static int work(const struct session_spec *s) {
	struct passwd *pw = getpwnam(s->user);
	if (!pw)
		return 1;
	struct pam_conv conv = {silent, NULL};
	pam_handle_t *h;
	if (pam_start(s->service, s->user, &conv, &h) != PAM_SUCCESS)
		return 1;
	char vt[16];
	snprintf(vt, sizeof(vt), "%d", s->vt);
	if (s->tty)
		pam_set_item(h, PAM_TTY, strrchr(s->tty, '/') + 1);
	put(h, "XDG_SESSION_CLASS", s->klass);
	put(h, "XDG_SESSION_TYPE", "wayland");
	put(h, "XDG_SEAT", "seat0");
	if (s->vt > 0)
		put(h, "XDG_VTNR", vt);
	int r = pam_setcred(h, PAM_ESTABLISH_CRED);
	if (r == PAM_SUCCESS)
		r = pam_open_session(h, 0);
	if (r != PAM_SUCCESS) {
		pam_end(h, r);
		return 1;
	}
	pid_t pid = fork();
	if (pid == 0)
		become(s, pw, h);
	child = pid;
	int status = 1;
	while (pid > 0 && waitpid(pid, &status, 0) < 0 && errno == EINTR)
		;
	pam_close_session(h, 0);
	pam_setcred(h, PAM_DELETE_CRED);
	pam_end(h, PAM_SUCCESS);
	return pid > 0 && WIFEXITED(status) ? WEXITSTATUS(status) : 1;
}

pid_t session_start(const struct session_spec *s) {
	pid_t pid = fork();
	if (pid != 0)
		return pid;
	sigset_t none;
	sigemptyset(&none);
	struct sigaction sa = {.sa_handler = forward};
	sigaction(SIGTERM, &sa, NULL);
	sigaction(SIGHUP, &sa, NULL);
	signal(SIGCHLD, SIG_DFL);
	sigprocmask(SIG_SETMASK, &none, NULL);
	_exit(work(s));
}
