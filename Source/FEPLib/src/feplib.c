/* SPDX-License-Identifier: Apache-2.0 */
/**
 * @file    feplib.c
 * @brief   OpenEPT Firmware Energy Profiling Library (FEPLib) - protocol core.
 *
 * Wire format (see Documentation/Protocol.md):
 *
 *     <type> ':' <payload> '\r'
 *
 *     type '0'  control  payload "START" / "STOP"  -> probe replies "OK\r"
 *     type '1'  energy point name (preceded by one SYNC edge)
 *     type '2'  info message
 *
 * @author  Dimitrije Lilic, Haris Turkmanovic
 */

#include <string.h>
#include "feplib.h"

#define FEPLIB_MSG_CONTROL  '0'
#define FEPLIB_MSG_EP       '1'
#define FEPLIB_MSG_INFO     '2'
#define FEPLIB_TERMINATOR   '\r'

#if FEPLIB_CFG_ARG_CHECKS
#  define FEPLIB_CHECK(cond, err)  do { if (!(cond)) { return (err); } } while (0)
#else
#  define FEPLIB_CHECK(cond, err)  do { } while (0)
#endif

/* ---------------------------------------------------------------------------------------- */
/* Helpers                                                                                   */
/* ---------------------------------------------------------------------------------------- */

static feplib_status_t prv_lock(const feplib_t *fep)
{
    const feplib_cfg_t *cfg = fep->cfg;
    if (cfg->os == NULL)
    {
        return FEPLIB_OK;
    }
    return (cfg->os->lock(cfg->os_ctx) == FEPLIB_OK) ? FEPLIB_OK : FEPLIB_ERR_LOCK;
}

static void prv_unlock(const feplib_t *fep)
{
    const feplib_cfg_t *cfg = fep->cfg;
    if (cfg->os != NULL)
    {
        cfg->os->unlock(cfg->os_ctx);
    }
}

static feplib_status_t prv_toggle_sync(feplib_t *fep)
{
    const feplib_cfg_t *cfg   = fep->cfg;
    uint8_t             level = (uint8_t)(fep->sync_level ^ 1u);

    if (cfg->port->sync_set(cfg->port_ctx, level) != FEPLIB_OK)
    {
        return FEPLIB_ERR_IO;
    }
    fep->sync_level = level;
    return FEPLIB_OK;
}

static feplib_status_t prv_check_payload(const char *payload, size_t len)
{
    FEPLIB_CHECK(payload != NULL, FEPLIB_ERR_PARAM);
    FEPLIB_CHECK((len > 0u) && (len <= FEPLIB_CFG_MAX_PAYLOAD_LEN), FEPLIB_ERR_PARAM);
#if FEPLIB_CFG_ARG_CHECKS
    /* '\r' would terminate the frame early on the probe side. */
    if (memchr(payload, FEPLIB_TERMINATOR, len) != NULL)
    {
        return FEPLIB_ERR_PARAM;
    }
#endif
    (void)payload;
    (void)len;
    return FEPLIB_OK;
}

/** Send "<type>:<payload>\r". Caller holds the lock and has validated the payload. */
static feplib_status_t prv_send_frame(feplib_t *fep, char type, const char *payload, size_t len)
{
    const feplib_port_t *port = fep->cfg->port;
    void                *pctx = fep->cfg->port_ctx;

#if FEPLIB_CFG_TX_BUFFER
    fep->tx[0] = (uint8_t)type;
    fep->tx[1] = (uint8_t)':';
    memcpy(&fep->tx[2], payload, len);
    fep->tx[len + 2u] = (uint8_t)FEPLIB_TERMINATOR;
    return (port->write(pctx, fep->tx, len + 3u) == FEPLIB_OK) ? FEPLIB_OK : FEPLIB_ERR_IO;
#else
    const uint8_t header[2] = { (uint8_t)type, (uint8_t)':' };
    const uint8_t term      = (uint8_t)FEPLIB_TERMINATOR;

    if ((port->write(pctx, header, sizeof(header)) != FEPLIB_OK) ||
        (port->write(pctx, (const uint8_t *)payload, len) != FEPLIB_OK) ||
        (port->write(pctx, &term, 1u) != FEPLIB_OK))
    {
        return FEPLIB_ERR_IO;
    }
    return FEPLIB_OK;
#endif
}

/**
 * Read one reply line and check it is "OK". Leading noise (e.g. a glitch byte on the RX
 * line at power-up) is tolerated: the line only has to *end* with "OK". '\n' is ignored.
 */
static feplib_status_t prv_read_ok(feplib_t *fep)
{
    const feplib_port_t *port  = fep->cfg->port;
    void                *pctx  = fep->cfg->port_ctx;
    uint8_t              prev2 = 0u;
    uint8_t              prev1 = 0u;
    uint32_t             count = 0u;
    uint8_t              byte;

    for (;;)
    {
        feplib_status_t st = port->read(pctx, &byte, FEPLIB_CFG_RESPONSE_TIMEOUT_MS);
        if (st == FEPLIB_ERR_TIMEOUT)
        {
            return FEPLIB_ERR_TIMEOUT;
        }
        if (st != FEPLIB_OK)
        {
            return FEPLIB_ERR_IO;
        }
        if (byte == (uint8_t)'\n')
        {
            continue;
        }
        if (byte == (uint8_t)FEPLIB_TERMINATOR)
        {
            return ((prev2 == (uint8_t)'O') && (prev1 == (uint8_t)'K')) ? FEPLIB_OK : FEPLIB_ERR_NACK;
        }
        if (++count > FEPLIB_CFG_MAX_RESPONSE_LEN)
        {
            return FEPLIB_ERR_NACK;
        }
        prev2 = prev1;
        prev1 = byte;
    }
}

/** 1 while another START/STOP attempt is allowed after @p attempts failed ones. */
#if FEPLIB_CFG_HANDSHAKE_ATTEMPTS == 0
#  define FEPLIB_RETRY_ALLOWED(attempts)  ((void)(attempts), 1)
#else
#  define FEPLIB_RETRY_ALLOWED(attempts)  ((attempts) < (uint32_t)FEPLIB_CFG_HANDSHAKE_ATTEMPTS)
#endif

/**
 * Send a control frame and wait for "OK", retrying within FEPLIB_CFG_HANDSHAKE_ATTEMPTS.
 *
 * A reply line that does not end in "OK" is retried like a timeout: the OpenEPT probe only
 * ever answers "OK", so such a line is noise on an idle or floating RX pin, or a corrupted
 * reply, not a refusal. FEPLIB_ERR_NACK is returned only when the last attempt got one.
 */
static feplib_status_t prv_control(feplib_t *fep, const char *cmd, size_t len)
{
    feplib_status_t st;
    uint32_t        attempt = 0u;

    FEPLIB_CHECK(fep != NULL, FEPLIB_ERR_PARAM);
    FEPLIB_CHECK(fep->initialized != 0u, FEPLIB_ERR_STATE);

    st = prv_lock(fep);
    if (st != FEPLIB_OK)
    {
        return st;
    }

    do
    {
        st = prv_send_frame(fep, FEPLIB_MSG_CONTROL, cmd, len);
        if (st == FEPLIB_OK)
        {
            st = prv_read_ok(fep);
        }
        attempt++;
    } while (((st == FEPLIB_ERR_TIMEOUT) || (st == FEPLIB_ERR_NACK)) && FEPLIB_RETRY_ALLOWED(attempt));

    prv_unlock(fep);
    return st;
}

static feplib_status_t prv_message(feplib_t *fep, char type, uint8_t mark, const char *payload, size_t len)
{
    feplib_status_t st;

    FEPLIB_CHECK(fep != NULL, FEPLIB_ERR_PARAM);
    FEPLIB_CHECK(fep->initialized != 0u, FEPLIB_ERR_STATE);
    st = prv_check_payload(payload, len);
    if (st != FEPLIB_OK)
    {
        return st;
    }

    st = prv_lock(fep);
    if (st != FEPLIB_OK)
    {
        return st;
    }
    if (mark != 0u)
    {
        st = prv_toggle_sync(fep);
    }
    if (st == FEPLIB_OK)
    {
        st = prv_send_frame(fep, type, payload, len);
    }
    prv_unlock(fep);
    return st;
}

/* ---------------------------------------------------------------------------------------- */
/* Public API                                                                                */
/* ---------------------------------------------------------------------------------------- */

feplib_status_t feplib_init(feplib_t *fep, const feplib_cfg_t *cfg)
{
    feplib_status_t st;

    /* Always checked: a bad port table would otherwise crash on first use. */
    if ((fep == NULL) || (cfg == NULL) || (cfg->port == NULL) || (cfg->port->write == NULL) ||
        (cfg->port->read == NULL) || (cfg->port->sync_set == NULL))
    {
        return FEPLIB_ERR_PARAM;
    }
    if ((cfg->os != NULL) && ((cfg->os->lock == NULL) || (cfg->os->unlock == NULL)))
    {
        return FEPLIB_ERR_PARAM;
    }

    memset(fep, 0, sizeof(*fep));
    fep->cfg = cfg;

    if ((cfg->os != NULL) && (cfg->os->init != NULL))
    {
        st = cfg->os->init(cfg->os_ctx);
        if (st != FEPLIB_OK)
        {
            return st;
        }
    }
    if (cfg->port->init != NULL)
    {
        st = cfg->port->init(cfg->port_ctx);
        if (st != FEPLIB_OK)
        {
            return st;
        }
    }
    if (cfg->port->sync_set(cfg->port_ctx, 0u) != FEPLIB_OK)
    {
        return FEPLIB_ERR_IO;
    }

    fep->sync_level  = 0u;
    fep->initialized = 1u;
    return FEPLIB_OK;
}

feplib_status_t feplib_start(feplib_t *fep)
{
    return prv_control(fep, "START", 5u);
}

feplib_status_t feplib_stop(feplib_t *fep)
{
    return prv_control(fep, "STOP", 4u);
}

feplib_status_t feplib_ep(feplib_t *fep, const char *name)
{
    FEPLIB_CHECK(name != NULL, FEPLIB_ERR_PARAM);
    return prv_message(fep, FEPLIB_MSG_EP, 1u, name, strlen(name));
}

feplib_status_t feplib_ep_n(feplib_t *fep, const char *name, size_t len)
{
    return prv_message(fep, FEPLIB_MSG_EP, 1u, name, len);
}

feplib_status_t feplib_ep_mark(feplib_t *fep)
{
    FEPLIB_CHECK(fep != NULL, FEPLIB_ERR_PARAM);
    FEPLIB_CHECK(fep->initialized != 0u, FEPLIB_ERR_STATE);
    return prv_toggle_sync(fep);
}

feplib_status_t feplib_ep_name(feplib_t *fep, const char *name, size_t len)
{
    return prv_message(fep, FEPLIB_MSG_EP, 0u, name, len);
}

feplib_status_t feplib_info(feplib_t *fep, const char *msg)
{
    FEPLIB_CHECK(msg != NULL, FEPLIB_ERR_PARAM);
    return prv_message(fep, FEPLIB_MSG_INFO, 0u, msg, strlen(msg));
}

const char *feplib_strerror(feplib_status_t status)
{
    switch (status)
    {
        case FEPLIB_OK:          return "ok";
        case FEPLIB_ERR_PARAM:   return "invalid argument";
        case FEPLIB_ERR_STATE:   return "not initialized";
        case FEPLIB_ERR_IO:      return "port I/O error";
        case FEPLIB_ERR_TIMEOUT: return "probe did not respond";
        case FEPLIB_ERR_NACK:    return "probe reply was not OK";
        case FEPLIB_ERR_LOCK:    return "lock failed";
        default:                 return "unknown error";
    }
}
