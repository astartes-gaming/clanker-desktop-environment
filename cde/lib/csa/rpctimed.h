/*
 * rpctimed.h - create RPC client handles with a time limit.
 *
 * clnt_create() asks the remote rpcbind for the port first and waits
 * 60 seconds (libtirpc) when the host does not answer: dtcm froze for
 * a minute when a calendar named an unreachable host, and rpc.cmsd
 * stopped serving everyone while it called back a client that had gone
 * away.  clnt_create_timed() (Solaris, the BSDs, libtirpc) takes the
 * limit as an argument; where it is missing this is plain clnt_create().
 *
 * Part of the Clanker Desktop Environment (LGPL-2.0-or-later).
 */
#ifndef _DTCM_RPCTIMED_H
#define _DTCM_RPCTIMED_H

#include <cde_config.h>
#include <rpc/rpc.h>

/* seconds to wait for the remote rpcbind */
#define _DtCM_CREATE_TIMEOUT	10

#ifdef HAVE_CLNT_CREATE_TIMED
#define _DtCm_clnt_create_timed(host, prog, vers, nettype, tvp) \
	clnt_create_timed((host), (prog), (vers), (nettype), (tvp))
#else
#define _DtCm_clnt_create_timed(host, prog, vers, nettype, tvp) \
	clnt_create((host), (prog), (vers), (nettype))
#endif

#endif /* _DTCM_RPCTIMED_H */
