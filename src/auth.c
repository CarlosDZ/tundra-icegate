#include <security/pam_appl.h>
#include <stdlib.h>
#include <string.h>

#include "auth.h"

static int answer(int n, const struct pam_message **msg,
                  struct pam_response **resp, void *data) {
	struct pam_response *r = calloc((size_t)n, sizeof(*r));
	if (!r)
		return PAM_BUF_ERR;
	for (int i = 0; i < n; i++)
		if (msg[i]->msg_style == PAM_PROMPT_ECHO_OFF ||
		    msg[i]->msg_style == PAM_PROMPT_ECHO_ON) {
			r[i].resp = strdup(data ? (const char *)data : "");
			if (!r[i].resp) {
				for (int k = 0; k < i; k++)
					free(r[k].resp);
				free(r);
				return PAM_BUF_ERR;
			}
		}
	*resp = r;
	return PAM_SUCCESS;
}

static void no_delay(int status, unsigned delay, void *data) {
	(void)status, (void)delay, (void)data;
}

int auth_check(const char *service, const char *user, const char *pass) {
	struct pam_conv conv = {answer, (void *)pass};
	pam_handle_t *h;
	if (pam_start(service, user, &conv, &h) != PAM_SUCCESS)
		return -1;
	pam_set_item(h, PAM_FAIL_DELAY, (const void *)no_delay);
	int r = pam_authenticate(h, PAM_DISALLOW_NULL_AUTHTOK);
	if (r == PAM_SUCCESS)
		r = pam_acct_mgmt(h, PAM_DISALLOW_NULL_AUTHTOK);
	pam_end(h, r);
	return r == PAM_SUCCESS ? 0 : -1;
}
