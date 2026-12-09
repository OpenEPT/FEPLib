/* SPDX-License-Identifier: Apache-2.0 */
/**
 * @file    feplib_port_linux.c
 * @brief   FEPLib port and OS layer for Linux.
 *
 * @author  Dimitrije Lilic, Haris Turkmanovic
 */

#define _DEFAULT_SOURCE /* cfmakeraw() */

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <linux/gpio.h>

#include "feplib_port_linux.h"

/* ---------------------------------------------------------------------------------------- */
/* Helpers                                                                                   */
/* ---------------------------------------------------------------------------------------- */

static int prv_baud_to_speed(uint32_t baud, speed_t *speed)
{
    switch (baud)
    {
        case 9600u:   *speed = B9600;   return 0;
        case 19200u:  *speed = B19200;  return 0;
        case 38400u:  *speed = B38400;  return 0;
        case 57600u:  *speed = B57600;  return 0;
        case 115200u: *speed = B115200; return 0;
        case 230400u: *speed = B230400; return 0;
        case 460800u: *speed = B460800; return 0;
        case 921600u: *speed = B921600; return 0;
        default:      return -1;
    }
}

static int prv_open_tty(const char *path, uint32_t baud)
{
    struct termios tio;
    speed_t        speed;
    int            fd;

    if ((path == NULL) || (prv_baud_to_speed(baud, &speed) != 0))
    {
        return -1;
    }
    fd = open(path, O_RDWR | O_NOCTTY | O_CLOEXEC);
    if (fd < 0)
    {
        return -1;
    }
    if (tcgetattr(fd, &tio) != 0)
    {
        close(fd);
        return -1;
    }
    cfmakeraw(&tio);
    tio.c_cflag |= (CLOCAL | CREAD);
    tio.c_cflag &= ~(CSTOPB | CRTSCTS);
    tio.c_cc[VMIN]  = 0;
    tio.c_cc[VTIME] = 0;
    if ((cfsetispeed(&tio, speed) != 0) || (cfsetospeed(&tio, speed) != 0) ||
        (tcsetattr(fd, TCSANOW, &tio) != 0))
    {
        close(fd);
        return -1;
    }
    (void)tcflush(fd, TCIOFLUSH);
    return fd;
}

static int prv_request_gpio(const char *chip, unsigned int line)
{
    struct gpio_v2_line_request req;
    int                         chip_fd;
    int                         rc;

    if (chip == NULL)
    {
        return -1;
    }
    chip_fd = open(chip, O_RDWR | O_CLOEXEC);
    if (chip_fd < 0)
    {
        return -1;
    }

    memset(&req, 0, sizeof(req));
    req.offsets[0]                     = line;
    req.num_lines                      = 1;
    req.config.flags                   = GPIO_V2_LINE_FLAG_OUTPUT;
    req.config.num_attrs               = 1;
    req.config.attrs[0].attr.id        = GPIO_V2_LINE_ATTR_ID_OUTPUT_VALUES;
    req.config.attrs[0].attr.values    = 0; /* start low */
    req.config.attrs[0].mask           = 1;
    strncpy(req.consumer, "feplib-sync", sizeof(req.consumer) - 1u);

    rc = ioctl(chip_fd, GPIO_V2_GET_LINE_IOCTL, &req);
    close(chip_fd);
    return (rc < 0) ? -1 : req.fd;
}

/* ---------------------------------------------------------------------------------------- */
/* Port                                                                                      */
/* ---------------------------------------------------------------------------------------- */

static feplib_status_t prv_init(void *ctx)
{
    feplib_linux_t *hw = (feplib_linux_t *)ctx;

    if (hw == NULL)
    {
        return FEPLIB_ERR_PARAM;
    }
    feplib_port_linux_close(hw);

    hw->tty_fd  = prv_open_tty(hw->tty, hw->baud);
    hw->gpio_fd = -1;
    if (hw->tty_fd < 0)
    {
        return FEPLIB_ERR_IO;
    }
    if (hw->sync_mode == FEPLIB_LINUX_SYNC_GPIO)
    {
        hw->gpio_fd = prv_request_gpio(hw->gpiochip, hw->gpio_line);
        if (hw->gpio_fd < 0)
        {
            close(hw->tty_fd);
            return FEPLIB_ERR_IO;
        }
    }
    hw->is_open = 1u;
    return FEPLIB_OK;
}

static feplib_status_t prv_write(void *ctx, const uint8_t *data, size_t len)
{
    feplib_linux_t *hw = (feplib_linux_t *)ctx;

    while (len > 0u)
    {
        ssize_t n = write(hw->tty_fd, data, len);
        if (n < 0)
        {
            if (errno == EINTR)
            {
                continue;
            }
            return FEPLIB_ERR_IO;
        }
        data += n;
        len  -= (size_t)n;
    }
    return FEPLIB_OK;
}

static feplib_status_t prv_read(void *ctx, uint8_t *byte, uint32_t timeout_ms)
{
    feplib_linux_t *hw = (feplib_linux_t *)ctx;
    struct pollfd   pfd;

    pfd.fd     = hw->tty_fd;
    pfd.events = POLLIN;

    for (;;)
    {
        int rc = poll(&pfd, 1, (int)timeout_ms);
        if (rc == 0)
        {
            return FEPLIB_ERR_TIMEOUT;
        }
        if (rc < 0)
        {
            if (errno == EINTR)
            {
                continue;
            }
            return FEPLIB_ERR_IO;
        }
        rc = (int)read(hw->tty_fd, byte, 1u);
        if (rc == 1)
        {
            return FEPLIB_OK;
        }
        if ((rc < 0) && (errno == EINTR))
        {
            continue;
        }
        return FEPLIB_ERR_IO;
    }
}

static feplib_status_t prv_sync_set(void *ctx, uint8_t level)
{
    feplib_linux_t *hw = (feplib_linux_t *)ctx;

    switch (hw->sync_mode)
    {
        case FEPLIB_LINUX_SYNC_GPIO:
        {
            struct gpio_v2_line_values values;
            values.bits = (level != 0u) ? 1u : 0u;
            values.mask = 1u;
            return (ioctl(hw->gpio_fd, GPIO_V2_LINE_SET_VALUES_IOCTL, &values) < 0) ? FEPLIB_ERR_IO : FEPLIB_OK;
        }
        case FEPLIB_LINUX_SYNC_RTS:
        case FEPLIB_LINUX_SYNC_DTR:
        {
            int bits = (hw->sync_mode == FEPLIB_LINUX_SYNC_RTS) ? TIOCM_RTS : TIOCM_DTR;
            return (ioctl(hw->tty_fd, (level != 0u) ? TIOCMBIS : TIOCMBIC, &bits) < 0) ? FEPLIB_ERR_IO : FEPLIB_OK;
        }
        case FEPLIB_LINUX_SYNC_NONE:
        default:
            return FEPLIB_OK;
    }
}

const feplib_port_t feplib_port_linux = { prv_init, prv_write, prv_read, prv_sync_set };

void feplib_port_linux_close(feplib_linux_t *hw)
{
    if ((hw == NULL) || (hw->is_open == 0u))
    {
        return;
    }
    if (hw->gpio_fd >= 0)
    {
        close(hw->gpio_fd);
    }
    close(hw->tty_fd);
    hw->tty_fd  = -1;
    hw->gpio_fd = -1;
    hw->is_open = 0u;
}

/* ---------------------------------------------------------------------------------------- */
/* OS layer (pthread)                                                                        */
/* ---------------------------------------------------------------------------------------- */

static feplib_status_t prv_os_init(void *ctx)
{
    feplib_posix_os_t *os = (feplib_posix_os_t *)ctx;
    if (os == NULL)
    {
        return FEPLIB_ERR_PARAM;
    }
    return (pthread_mutex_init(&os->mutex, NULL) == 0) ? FEPLIB_OK : FEPLIB_ERR_LOCK;
}

static feplib_status_t prv_os_lock(void *ctx)
{
    feplib_posix_os_t *os = (feplib_posix_os_t *)ctx;
    return (pthread_mutex_lock(&os->mutex) == 0) ? FEPLIB_OK : FEPLIB_ERR_LOCK;
}

static void prv_os_unlock(void *ctx)
{
    feplib_posix_os_t *os = (feplib_posix_os_t *)ctx;
    (void)pthread_mutex_unlock(&os->mutex);
}

const feplib_os_t feplib_os_posix = { prv_os_init, prv_os_lock, prv_os_unlock };
