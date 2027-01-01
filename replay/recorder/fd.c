#include "replay/recorder/fd.h"

#if SNAPSHOT_AVAILABLE

    #include <errno.h>
    #include <stdint.h>
    #include <sys/socket.h>
    #include <unistd.h>

bool RecorderFd_ReadAll(const int fd, void *const data, const size_t size)
{
    uint8_t *at = data;
    for (size_t left = size; left > 0;) {
        const ssize_t count = read(fd, at, left);
        if (count < 0 && errno == EINTR) {
            continue;
        }
        if (count <= 0) {
            return false;
        }
        at += count;
        left -= (size_t)count;
    }
    return true;
}

// On a socket, send() with MSG_NOSIGNAL reports a closed peer as an error
// instead of raising SIGPIPE. A pipe has no such flag and takes write().
static ssize_t M_Write(const int fd, const void *const data, const size_t size)
{
    const ssize_t count = send(fd, data, size, MSG_NOSIGNAL);
    if (count < 0 && errno == ENOTSOCK) {
        return write(fd, data, size);
    }
    return count;
}

bool RecorderFd_WriteAll(
    const int fd, const void *const data, const size_t size)
{
    const uint8_t *at = data;
    for (size_t left = size; left > 0;) {
        const ssize_t count = M_Write(fd, at, left);
        if (count < 0 && errno == EINTR) {
            continue;
        }
        if (count <= 0) {
            return false;
        }
        at += count;
        left -= (size_t)count;
    }
    return true;
}

#endif
