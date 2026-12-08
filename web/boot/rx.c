/*
 * Tiny freestanding MIPS32r2 (O32, little-endian) HTTP POST receiver for Popcorn Hour A-210.
 * Zero libc dependencies (~2.5 KB stripped ELF).
 *
 * Listens on 0.0.0.0:9090 with CORS + Private Network headers:
 *   OPTIONS *            -> 204 No Content (CORS preflight)
 *   POST /kjump.ko       -> writes raw body to /tmp/netboot/kjump.ko
 *   POST /vmlinux.bin    -> writes raw body to /tmp/netboot/vmlinux.bin
 *   POST /quit           -> 200 OK and exits cleanly
 */

#define __NR_exit        4001
#define __NR_read        4003
#define __NR_write       4004
#define __NR_open        4005
#define __NR_close       4006
#define __NR_accept      4168
#define __NR_bind        4169
#define __NR_listen      4174
#define __NR_setsockopt  4181
#define __NR_socket      4183

#define AF_INET          2
#define SOCK_STREAM      2   /* MIPS Linux: SOCK_STREAM = 2 (NOT 1!) */
#define SOL_SOCKET       0xffff /* MIPS Linux: SOL_SOCKET = 0xffff */
#define SO_REUSEADDR     0x0004
#define O_WRONLY         1
#define O_CREAT          0x0100 /* MIPS Linux: O_CREAT = 0x100 */
#define O_TRUNC          0x0200 /* MIPS Linux: O_TRUNC = 0x200 */

static inline long sys1(long n, long a0) {
    register long v0 __asm__("$2") = n;
    register long r4 __asm__("$4") = a0;
    register long r7 __asm__("$7");
    __asm__ volatile("syscall" : "+r"(v0), "=r"(r7) : "r"(r4)
                     : "$1","$3","$8","$9","$10","$11","$12","$13","$14","$15","$24","$25","memory");
    return r7 ? -v0 : v0;
}

static inline long sys3(long n, long a0, long a1, long a2) {
    register long v0 __asm__("$2") = n;
    register long r4 __asm__("$4") = a0;
    register long r5 __asm__("$5") = a1;
    register long r6 __asm__("$6") = a2;
    register long r7 __asm__("$7");
    __asm__ volatile("syscall" : "+r"(v0), "=r"(r7) : "r"(r4), "r"(r5), "r"(r6)
                     : "$1","$3","$8","$9","$10","$11","$12","$13","$14","$15","$24","$25","memory");
    return r7 ? -v0 : v0;
}

static inline long sys5(long n, long a0, long a1, long a2, long a3, long a4) {
    register long v0 __asm__("$2") = n;
    register long r4 __asm__("$4") = a0;
    register long r5 __asm__("$5") = a1;
    register long r6 __asm__("$6") = a2;
    register long r7 __asm__("$7") = a3;
    long sp_args[5];
    sp_args[4] = a4;
    __asm__ volatile(
        "addiu $sp, $sp, -24\n"
        "sw %6, 16($sp)\n"
        "syscall\n"
        "addiu $sp, $sp, 24\n"
        : "+r"(v0), "+r"(r7)
        : "r"(r4), "r"(r5), "r"(r6), "r"(r7), "r"(a4)
        : "$1","$3","$8","$9","$10","$11","$12","$13","$14","$15","$24","$25","memory"
    );
    return r7 ? -v0 : v0;
}

static int slen(const char *s) {
    int n = 0;
    while (s[n]) n++;
    return n;
}

static void write_all(int fd, const char *buf, int len) {
    int off = 0;
    while (off < len) {
        long w = sys3(__NR_write, fd, (long)(buf + off), len - off);
        if (w <= 0) break;
        off += (int)w;
    }
}

static int starts_with(const char *s, const char *p) {
    while (*p) {
        if (*s++ != *p++) return 0;
    }
    return 1;
}

static int parse_content_length(const char *hdr, int hlen) {
    for (int i = 0; i < hlen - 16; i++) {
        char c0 = hdr[i] | 32;
        if (c0 == 'c' && (hdr[i+8] | 32) == 'l' && (hdr[i+14] == ':')) {
            int j = i + 15;
            while (j < hlen && (hdr[j] == ' ' || hdr[j] == '\t')) j++;
            int val = 0;
            while (j < hlen && hdr[j] >= '0' && hdr[j] <= '9') {
                val = val * 10 + (hdr[j] - '0');
                j++;
            }
            return val;
        }
    }
    return -1;
}

static char buf[8192];

static const char RESP_OPT[] =
    "HTTP/1.1 204 No Content\r\n"
    "Access-Control-Allow-Origin: *\r\n"
    "Access-Control-Allow-Methods: POST, OPTIONS\r\n"
    "Access-Control-Allow-Headers: Content-Type\r\n"
    "Access-Control-Allow-Private-Network: true\r\n"
    "Connection: close\r\n\r\n";

static const char RESP_OK[] =
    "HTTP/1.1 200 OK\r\n"
    "Content-Type: application/json\r\n"
    "Access-Control-Allow-Origin: *\r\n"
    "Access-Control-Allow-Private-Network: true\r\n"
    "Content-Length: 15\r\n"
    "Connection: close\r\n\r\n"
    "{\"status\":\"ok\"}";

static const char RESP_ERR[] =
    "HTTP/1.1 400 Bad Request\r\n"
    "Access-Control-Allow-Origin: *\r\n"
    "Access-Control-Allow-Private-Network: true\r\n"
    "Content-Length: 0\r\n"
    "Connection: close\r\n\r\n";

struct sockaddr_in {
    unsigned short sin_family;
    unsigned short sin_port;
    unsigned int   sin_addr;
    unsigned char  sin_zero[8];
};

void __start(void) {
    int srv = (int)sys3(__NR_socket, AF_INET, SOCK_STREAM, 0);
    if (srv < 0) sys1(__NR_exit, 1);

    int one = 1;
    sys5(__NR_setsockopt, srv, SOL_SOCKET, SO_REUSEADDR, (long)&one, 4);

    struct sockaddr_in addr;
    addr.sin_family = AF_INET;
    addr.sin_port = (unsigned short)((9090 >> 8) | ((9090 & 0xff) << 8)); /* htons(9090) */
    addr.sin_addr = 0;
    for (int i = 0; i < 8; i++) addr.sin_zero[i] = 0;

    if (sys3(__NR_bind, srv, (long)&addr, sizeof(addr)) < 0) sys1(__NR_exit, 2);
    if (sys3(__NR_listen, srv, 4, 0) < 0) sys1(__NR_exit, 3);

    for (;;) {
        int cli = (int)sys3(__NR_accept, srv, 0, 0);
        if (cli < 0) continue;

        /* Read HTTP headers up to \r\n\r\n */
        int total = 0, hdr_end = -1;
        while (total < (int)sizeof(buf) - 1) {
            long n = sys3(__NR_read, cli, (long)(buf + total), sizeof(buf) - 1 - total);
            if (n <= 0) break;
            total += (int)n;
            buf[total] = 0;
            for (int i = 0; i <= total - 4; i++) {
                if (buf[i] == '\r' && buf[i+1] == '\n' && buf[i+2] == '\r' && buf[i+3] == '\n') {
                    hdr_end = i + 4;
                    break;
                }
            }
            if (hdr_end >= 0) break;
        }

        if (hdr_end < 0) {
            sys1(__NR_close, cli);
            continue;
        }

        if (starts_with(buf, "OPTIONS ")) {
            write_all(cli, RESP_OPT, slen(RESP_OPT));
            sys1(__NR_close, cli);
            continue;
        }

        if (starts_with(buf, "POST /quit")) {
            write_all(cli, RESP_OK, slen(RESP_OK));
            sys1(__NR_close, cli);
            sys1(__NR_close, srv);
            sys1(__NR_exit, 0);
        }

        const char *out_path = 0;
        if (starts_with(buf, "POST /kjump.ko")) {
            out_path = "/tmp/netboot/kjump.ko";
        } else if (starts_with(buf, "POST /vmlinux.bin")) {
            out_path = "/tmp/netboot/vmlinux.bin";
        }

        int clen = parse_content_length(buf, hdr_end);
        if (!out_path || clen <= 0) {
            write_all(cli, RESP_ERR, slen(RESP_ERR));
            sys1(__NR_close, cli);
            continue;
        }

        int fd = (int)sys3(__NR_open, (long)out_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (fd < 0) {
            write_all(cli, RESP_ERR, slen(RESP_ERR));
            sys1(__NR_close, cli);
            continue;
        }

        int written = 0;
        int extra = total - hdr_end;
        if (extra > 0) {
            if (extra > clen) extra = clen;
            write_all(fd, buf + hdr_end, extra);
            written += extra;
        }

        while (written < clen) {
            int want = clen - written;
            if (want > (int)sizeof(buf)) want = (int)sizeof(buf);
            long n = sys3(__NR_read, cli, (long)buf, want);
            if (n <= 0) break;
            write_all(fd, buf, (int)n);
            written += (int)n;
        }
        sys1(__NR_close, fd);

        if (written == clen) {
            write_all(cli, RESP_OK, slen(RESP_OK));
        } else {
            write_all(cli, RESP_ERR, slen(RESP_ERR));
        }
        sys1(__NR_close, cli);
    }
}
