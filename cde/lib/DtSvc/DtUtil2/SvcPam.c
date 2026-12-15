/*
 * CDE - Common Desktop Environment
 *
 * Copyright (c) 1993-2012, The Open Group. All rights reserved.
 *
 * These libraries and programs are free software; you can
 * redistribute them and/or modify them under the terms of the GNU
 * Lesser General Public License as published by the Free Software
 * Foundation; either version 2 of the License, or (at your option)
 * any later version.
 *
 * These libraries and programs are distributed in the hope that
 * they will be useful, but WITHOUT ANY WARRANTY; without even the
 * implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR
 * PURPOSE. See the GNU Lesser General Public License for more
 * details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with these libraries and programs; if not, write
 * to the Free Software Foundation, Inc., 51 Franklin Street, Fifth
 * Floor, Boston, MA 02110-1301 USA
 */

/*
 * Header Files
 */

#include <stdlib.h>
#include <string.h>
#include <security/pam_appl.h>

/*
 * Local function declarations
 */

static int login_conv(int num_msg, const struct pam_message **msg,
        struct pam_response **response, void *appdata_ptr);

/*
 * Local structures and variables
 */

static struct pam_conv pam_conv = {login_conv, NULL};
static char *saved_user_passwd;
static pam_handle_t *pamh;

static int PamStart(const char *service_name, const char *user,
		    const char *display_name, int update_user)
{
    int status = PAM_SUCCESS;
    char *colon, *hostname;

    if (pamh) {
	/* Reuse the handle, but for this service and user. */
	status = PAM_SUCCESS;
	if (service_name)
	    status = pam_set_item(pamh, PAM_SERVICE, service_name);

	if (status == PAM_SUCCESS && update_user && user)
	    status = pam_set_item(pamh, PAM_USER, user);
    }
    else {
	status = pam_start(service_name, user, &pam_conv, &pamh);
    }

    if (status != PAM_SUCCESS) goto done;

    if (!display_name) goto done;

    if (display_name[0] == ':') {
	status = pam_set_item(pamh, PAM_TTY, display_name);
	goto done;
    }

    if (!(hostname = strdup(display_name))) {
	status = PAM_BUF_ERR;
	goto done;
    }

    if (colon = strrchr(hostname, ':')) *colon = '\0';

    status = pam_set_item(pamh, PAM_RHOST, hostname);

    free(hostname);

done:
    if (status != PAM_SUCCESS && pamh && pam_end(pamh, status) == PAM_SUCCESS)
	pamh = NULL;

    return status;
}

/**
 * @brief Authenticate that user / password combination is legal for this
 *        system.
 *
 * @param service_name
 * @param user
 * @param display_name
 * @param user_passwd
 *
 * @return See pam_authenticate.
 */
int _DtSvcPamAuthenticate(const char *service_name, const char *user,
			  const char *display_name, const char *user_passwd)
{
    int status;

    if (!user_passwd) return PAM_AUTH_ERR;

    if ((status = PamStart(service_name, user, display_name, 1)) != PAM_SUCCESS)
	return status;

    saved_user_passwd = (char *) user_passwd;

    /*
     * Forget the token from any earlier attempt on this handle (the
     * dtsession screen lock reuses it): modules such as pam_unix use a
     * cached PAM_AUTHTOK instead of asking again, so a single mistyped
     * password would otherwise make every later attempt fail.
     */
    (void) pam_set_item(pamh, PAM_AUTHTOK, NULL);

    /*
     * Whether an account without a password may log in is the PAM
     * configuration's choice (pam_unix "nullok"), as with other login
     * screens: CDE's own /etc/pam.d/dtlogin and dtsession leave it out,
     * so blank passwords stay refused unless an administrator adds it.
     */
    return pam_authenticate(pamh, 0);
}

/*
 * Clanker: account management (expired or locked accounts, pam_access,
 * pam_nologin...) for the handle _DtSvcPamAuthenticate set up.  Login
 * only: the screen lock does not call it.
 */
int _DtSvcPamAcctMgmt(void)
{
    return pamh ? pam_acct_mgmt(pamh, 0) : PAM_SYSTEM_ERR;
}

/*
 * Screen locking does not need to retain a PAM session or credentials.
 * Start and end a separate transaction for every password attempt.
 */
int _DtSvcPamAuthenticateOnce(const char *service_name, const char *user,
                              const char *user_passwd)
{
    pam_handle_t *handle = NULL;
    struct pam_conv conv = {login_conv, (void *) user_passwd};
    int status, end_status;

    if (!service_name || !user || !user_passwd || !*user_passwd)
        return PAM_AUTH_ERR;

    status = pam_start(service_name, user, &conv, &handle);
    if (status != PAM_SUCCESS)
        return status;

    status = pam_authenticate(handle, PAM_DISALLOW_NULL_AUTHTOK);
    end_status = pam_end(handle, status);
    return status == PAM_SUCCESS ? end_status : status;
}

/**
 * @brief Start PAM session management.
 *
 * @param service_name
 * @param user
 * @param display_name
 *
 * @return See pam_open_session.
 */
char **_DtSvcPamGetEnvList(void)
{
    return pamh ? pam_getenvlist(pamh) : NULL;
}

int _DtSvcPamOpenSession(const char *service_name, const char *user,
			 const char *display_name)
{
    int status;

    if ((status = PamStart(service_name, user, display_name, 0)) != PAM_SUCCESS)
	return status;

    return pam_open_session(pamh, 0);
}

/**
 * @brief Terminate PAM session management.
 *
 * @param service_name
 * @param user
 * @param display_name
 *
 * @return See pam_close_session.
 */
int _DtSvcPamCloseSession(const char *service_name, const char *user,
			  const char *display_name)
{
    int status;

    if ((status = PamStart(service_name, user, display_name, 0)) != PAM_SUCCESS)
	return status;

    return pam_close_session(pamh, 0);
}

/**
 * @brief Set Users login credentials.
 *
 * @param service_name
 * @param user
 * @param display_name
 *
 * @return See pam_setcred.
 */
int _DtSvcPamSetcred(const char *service_name, const char *user,
		     const char *display_name)
{
    int status;

    if ((status = PamStart(service_name, user, display_name, 0)) != PAM_SUCCESS)
	return status;

    return pam_setcred(pamh, PAM_ESTABLISH_CRED);
}

/*****************************************************************************
 * login_conv():
 *
 * This is a conv (conversation) function called from the PAM
 * authentication scheme.  It returns the user's password when requested by
 * internal PAM authentication modules and also logs any internal PAM error
 * messages.
 *****************************************************************************/

static int login_conv(int num_msg, const struct pam_message **msg,
        struct pam_response **response, void *appdata_ptr)
{
    const char *password = appdata_ptr ? appdata_ptr : saved_user_passwd;
    struct pam_response *r;
    int i;

    if (!response)
        return PAM_CONV_ERR;
    *response = NULL;
    if (num_msg <= 0 || !msg)
        return PAM_CONV_ERR;

    r = calloc(num_msg, sizeof(*r));
    if (!r)
        return PAM_BUF_ERR;

    for (i = 0; i < num_msg; i++) {
        if (!msg[i])
            goto fail;
        switch (msg[i]->msg_style) {
        case PAM_PROMPT_ECHO_OFF:
            if (!password)
                goto fail;
            r[i].resp = strdup(password);
            if (!r[i].resp)
                goto fail;
            break;
        case PAM_ERROR_MSG:
        case PAM_TEXT_INFO:
            break;
        default:
            goto fail;
        }
    }

    *response = r;
    return PAM_SUCCESS;

fail:
    for (i = 0; i < num_msg; i++) {
        if (r[i].resp) {
            memset(r[i].resp, 0, strlen(r[i].resp));
            free(r[i].resp);
        }
    }
    free(r);
    return PAM_CONV_ERR;
}
