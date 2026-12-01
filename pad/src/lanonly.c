// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// controltogether-pad plays with a console in the same network (or at an address it can reach)
// and never over the internet through PSN. The library's part for that (lib/src/remote/holepunch.c,
// with curl, json-c, miniupnpc and libevent, and lib/src/aia.c for curl's certificates) is left
// out of its build; these are the few functions the rest of the library calls of it. The session
// calls them only when ChiakiConnectInfo.holepunch_session is set, which this program never does.

#ifndef _WIN32
#include <netinet/in.h>
#endif
#include <chiaki/remote/holepunch.h>

#include <string.h>

// lib/src/aia.h (which needs curl's headers): chiaki_lib_init() calls it
ChiakiErrorCode chiaki_aia_init(void);

ChiakiErrorCode chiaki_aia_init(void)
{
	return CHIAKI_ERR_SUCCESS;
}

CHIAKI_EXPORT ChiakiHolepunchRegistInfo chiaki_get_regist_info(ChiakiHolepunchSession session)
{
	(void)session;
	ChiakiHolepunchRegistInfo info;
	memset(&info, 0, sizeof(info));
	return info;
}

CHIAKI_EXPORT void chiaki_get_ps_selected_addr(ChiakiHolepunchSession session, char *ps_ip)
{
	(void)session;
	if(ps_ip)
		ps_ip[0] = '\0';
}

CHIAKI_EXPORT uint16_t chiaki_get_ps_ctrl_port(ChiakiHolepunchSession session)
{
	(void)session;
	return 0;
}

CHIAKI_EXPORT chiaki_socket_t *chiaki_get_holepunch_sock(ChiakiHolepunchSession session, ChiakiHolepunchPortType type)
{
	(void)session;
	(void)type;
	return NULL;
}

CHIAKI_EXPORT ChiakiErrorCode holepunch_session_create_offer(ChiakiHolepunchSession session)
{
	(void)session;
	return CHIAKI_ERR_UNINITIALIZED;
}

CHIAKI_EXPORT ChiakiErrorCode chiaki_holepunch_session_punch_hole(ChiakiHolepunchSession session, ChiakiHolepunchPortType port_type)
{
	(void)session;
	(void)port_type;
	return CHIAKI_ERR_UNINITIALIZED;
}

CHIAKI_EXPORT void chiaki_holepunch_session_fini(ChiakiHolepunchSession session)
{
	(void)session;
}
