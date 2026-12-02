/* ParlorNet: PARLORNET/1 over the serial line (net.h).
   The client sends CR LF as its line ending, from its opening line on, so the server ends its lines with CR
   LF too; a line is read up to either byte, and empty lines are skipped. A line is fields cut at TAB, and the
   message type names come from two packed tables (names.txt). The server sends only in reply to a request,
   and after PAGE (net_paged) at most PAG_BYTES of a reply at a time: a part, ended by MORE when more is left,
   which waits until the client asks for it with MORE. So a part is read whole into rbuf while it comes, and its
   lines are handed out (r_each) only after: without the serial card's interrupt only the read loop takes the
   bytes in time.

   A reply that comes but has no final line has lost a byte on the line (noise, a modem's buffer, an interrupt
   held off too long): the line itself is still there, since a line that has gone says NO CARRIER or
   nothing at all. net_req then waits for the line to be quiet and sends a request that changes nothing
   (EVENTS, LIST, TIME and the like) again, up to twice, with nothing on the screen, and its lines are handed
   out again from the first (r_n 0); a request that changes something (MOVE, CHAT, NEW and the like) is not
   sent again, since it may have taken: net_unsure says so, and the caller reads the table or the list again
   to see. */
#define NAMES_TABLE                     /* (names.h then has the tables) */
#include <string.h>
#include "machine.h"
#include "net.h"

/* The reply buffer, at the start of low memory (REPLY, a page's start, for the help pages), and the lines of
   text for pages. */
#pragma bss-name (push, "REPLY")
static char rbuf[RBUF];
#pragma bss-name (pop)
#pragma bss-name (push, "LOWBSS")
char *pg_line[PG_LINES];
#pragma bss-name (pop)
unsigned char pg_n;

#ifdef MACHINE_LOW_LINES
LOWBSS_BEGIN
#endif
char r_text[128];
char q[128];
#ifdef MACHINE_LOW_LINES
LOWBSS_END
#endif
unsigned char r_n, r_stop, r_more;
void (*r_each)(void);
char *r_final;
unsigned char net_wait, net_stopped, net_key;
unsigned char net_lost;
unsigned char net_unsure;
unsigned char net_again;                /* requests sent again after a broken reply (the labs read it) */
char *w[MAXW];
unsigned char wn;
unsigned char w_sep = 9;                /* what words() cuts at (a TAB; a space for a text of words) */
unsigned char q_room;                   /* the characters of the line that q_kinds leaves free */

static char *kept;                      /* where net_keep puts the next line it keeps */
static unsigned char keeping;           /* net_keep kept a line: no more pages into rbuf */
static unsigned char in_page;           /* data lines in the page just handed out */
static const char *sent;                /* the line sent last, which a terminal line may echo */
static unsigned char q_kind = 255;      /* the name of the request being built (an offset into rq_names), or 255
                                           when q holds something else */

char *net_rbuf(void)
{
    return rbuf;
}

void net_send_line(const char *s)
{
    sent = s;
    while (*s)
        ser_put(*s++);
    ser_put(13);
    ser_put(10);
}

void net_opening(void)
{
    net_send_line("PARLORNET/1");
}

/* The page in rbuf, n bytes of lines each ended by a 0 (from ser_reply): its data lines handed out. Its last
   line ends it when ser_reply found it a final line or MORE (sr_final); the final line stays in rbuf for
   r_final. Returns sr_final. The line sent last, echoed by a terminal line in between, is skipped once as
   the page's first line, since a reply line can read the same (a blank line) further on. */
static unsigned char __fastcall__ hand_out(unsigned int n)
{
    static char *p, *end;
    static unsigned char first, len;
    p = rbuf;
    end = rbuf + n;
    kept = rbuf;
    in_page = 0;
    first = 1;
    rbuf[n] = 0;
    for (; p < end; p += len + 1, first = 0) {
        len = strlen(p);
        if (sr_final && p + len + 1 >= end) {
            if (sr_final != 'M')
                r_final = p;
            break;
        }
        if ((first && strcmp(p, sent) == 0) || r_stop)
            continue;
        strcpy(r_text, p);
        ++in_page;
        if (r_each)
            r_each();
        ++r_n;
    }
    return sr_final;
}

static unsigned int got;                /* the bytes of the last page */
static unsigned int gap;                /* for the next reply, sr_gap; 0: as long as sr_ticks */

/* The first page of the reply to a request that waits. The line is looked at a tick at a time (the reader
   gives up when the next tick comes, so 0 means one tick at most), and the keyboard and the mouse between, so
   that the program can answer its player while the parlor holds the request. Once the player has pressed a
   key or clicked (net_key), STOP goes out, and the wait's own reply comes first, as soon as the parlor has it.
   If nothing comes within a minute (the wait is half of it at most), that is no reply. */
static unsigned int wait_reply(void)
{
    static unsigned int t0;
    t0 = ticks;
    sr_ticks = 0;
    while (!(got = ser_reply())) {
        if ((net_key = ui_poll()) != 0) {
            net_stopped = 1;
            net_send_line(rq_names + RQ_STOP);
            sr_ticks = 1800;
            return got = ser_reply();
        }
        if (ticks - t0 > 3600)
            break;
    }
    return got;
}

/* Pages read and handed out until the final line, a page that broke, or a stop with pages left (r_more).
   The final line's kind, or R_NONE with net_lost set when none came. */
static unsigned char __fastcall__ read_pages(unsigned int secs)
{
    unsigned char end, k;
    for (k = net_wait;; k = 0) {        /* (the first page of a request that waits is wait_reply's) */
        sr_buf = rbuf;
        sr_max = RBUF;
        sr_ticks = secs * 60;
        sr_gap = gap ? gap : sr_ticks;
        sr_any = 0;
        end = hand_out(got = k ? wait_reply() : ser_reply());
        if (end != 'M')
            break;
        if (!in_page && strcmp(sent, rq_names + RQ_MORE) == 0)
            continue;                   /* (our MORE, echoed: the part is still to come) */
        if (r_stop || keeping) {
            r_more = 1;
            gap = 0;
            return R_OK;
        }
        net_send_line(rq_names + RQ_MORE);
    }
    gap = 0;
    if (!end || end == 'N') {           /* (no final line, or NO CARRIER) */
        net_lost = 1;
        r_final = 0;
        return R_NONE;
    }
    k = end == 'O' ? R_OK : end == 'E' ? R_ERR : R_ASK;
    if (k == R_ERR && (err_is(r_final, "SIGNEDOUT") || err_is(r_final, "IDLE") || err_is(r_final, "TOOLONG")))
        net_lost = 1;
    return k;
}

static void start(void)
{
    r_n = r_stop = r_more = keeping = 0;
    r_final = 0;
}

unsigned char net_reply(unsigned int secs)
{
    start();
    return read_pages(secs);
}

/* Read one line, waiting up to t ticks. 1 if a line came. */
unsigned char net_line(unsigned int t)
{
    start();
    sr_buf = rbuf;
    sr_max = RBUF;
    sr_ticks = sr_gap = t;
    sr_any = 1;
    hand_out(got = ser_reply());
    return got != 0;
}

char *net_keep(const char *s)
{
    char *k = kept;
    strcpy(kept, s);
    kept += strlen(s) + 1;
    keeping = 1;
    return k;
}

void net_text(void)
{
    const char *s = r_text;
    if (!r_n)
        pg_n = 0;
    if (strncmp(s, rp_names + RP_INFO, 4) == 0 && (!s[4] || s[4] == 9))
        s += s[4] ? 5 : 4;              /* "INFO text" -> "text"; "INFO" alone, an empty line */
    if (pg_n < PG_LINES)
        pg_line[pg_n++] = net_keep(s);
    else
        r_stop = 1;
}

unsigned char net_more(void)
{
    unsigned char k;
    if (!r_more)
        return R_OK;
    r_stop = r_more = keeping = 0;
    net_send_line(rq_names + RQ_MORE);
    gap = 4 * 60;
    k = read_pages(30);
    if (k == R_NONE && got && sr_final != 'N')
        net_lost = 0;                   /* (the rest of the reply came broken, not the line) */
    return k;
}

void net_paged(void)
{
    q_req(RQ_PAGE);
    q_num(PAG_BYTES);
    net_req();
}

unsigned char net_req(void)
{
    static unsigned char k;
#if MACHINE_SERIAL
    static unsigned char n;
    net_unsure = 0;
    n = 3;
again:
#endif
    k = R_NONE;
    if (net_lost)
        goto done;
    start();
    net_stopped = 0;
    ser_drop();
    net_send_line(q);
#if MACHINE_SERIAL
    gap = 4 * 60;                       /* 30 seconds for the parlor; 4 without a byte once it answers */
#endif
    k = read_pages(30);
    if (net_stopped && k != R_NONE) {   /* (STOP's own OK comes after the wait's reply, and is no wait) */
        net_wait = 0;
        read_pages(30);
    }
#if MACHINE_SERIAL
    if (k != R_NONE || !got || sr_final == 'N')
        goto done;
    net_lost = 0;                       /* the reply came broken, not the line */
    sr_buf = rbuf;                      /* on until half a second of quiet */
    sr_max = RBUF;
    sr_any = 1;
    do
        sr_ticks = sr_gap = 30;
    while (ser_reply());
    if (net_stopped)                    /* (the player has gone on: the lobby asks again by itself) */
        goto done;
    if (q_kind < RQ_UNSURE && --n) {
        ++net_again;
        goto again;
    }
    if (q_kind >= RQ_UNSURE && q_kind < RQ_SESSION)
        net_unsure = 1;
    else
        net_lost = 1;
    k = R_NONE;
#endif
done:
    r_each = 0;
    net_wait = 0;
    return k;
}

void __fastcall__ q_set(const char *s)
{
    strcpy(q, s);
    q_kind = 255;
}

void __fastcall__ q_req(unsigned char rq)
{
    strcpy(q, rq_names + rq);
    q_kind = rq;
}

/* Adds s to q as it is typed: a TAB in it becomes four spaces, so that it cannot cut the field. */
void __fastcall__ q_cat(const char *s)
{
    static unsigned char n;
    static char c;
    n = strlen(q);
    while ((c = *s++) != 0 && n < LINE_MAX) {
        if (c == 9) {
            if (n > LINE_MAX - 4)
                break;
            memset(q + n, ' ', 3);
            n += 3;
            c = ' ';
        }
        q[n++] = c;
    }
    q[n] = 0;
}

/* A field: a TAB, then s. */
void __fastcall__ q_add(const char *s)
{
    static unsigned char n;
    n = strlen(q);
    if (n < LINE_MAX) {
        q[n] = 9;
        q[n + 1] = 0;
    }
    q_cat(s);
}

void __fastcall__ q_num(unsigned int n)
{
    q_add(utoa10(n));
}

/* A move's fields as the wire has them: a TAB, then s exactly as it is. A TAB in s stays a TAB, since the
   caller put it there between two fields (net.h). */
void __fastcall__ q_fields(const char *s)
{
    static unsigned char n;
    n = strlen(q);
    if (n < LINE_MAX)
        q[n++] = 9;
    while (*s && n < LINE_MAX)
        q[n++] = *s++;
    q[n] = 0;
}

/* The event kinds RP_xxx ended by 0, written with commas after what q holds: as many whole names as leave
   room more characters on the line. */
void __fastcall__ q_kinds(const unsigned char *k)
{
    static unsigned char n;
    static const char *p;
    for (; *k; ++k) {
        p = rp_names + *k;
        n = strlen(q);
        if (n + strlen(p) + 1 + q_room > LINE_MAX)
            break;
        if (q[n - 1] != '=' && q[n - 1] != '/')
            q[n++] = ',';
        strcpy(q + n, p);
    }
}

/* The constant of the reply name or event kind that s is, or 255. */
unsigned char __fastcall__ rp_find(const char *s)
{
    static unsigned char i;
    for (i = 0; i < sizeof rp_names - 1; i += strlen(rp_names + i) + 1)
        if (strcmp(rp_names + i, s) == 0)
            return i;
    return 255;
}

unsigned char __fastcall__ is_rp(const char *s, unsigned char rp)
{
    return rp_find(s) == rp;
}

char *__fastcall__ utoa10(unsigned int n)
{
    static char b[6];
    unsigned char i = 5;
    b[5] = 0;
    do {
        b[--i] = '0' + n % 10;
        n /= 10;
    } while (n);
    return b + i;
}

/* The fields of a line, cut at each TAB in place: an empty one stays, as the empty field it is. */
unsigned char __fastcall__ words(char *s)
{
    wn = 0;
    if (!*s)
        return 0;
    for (;;) {
        w[wn++] = s;
        s = strchr(s, w_sep);
        if (!s || wn == MAXW)
            return wn;
        *s++ = 0;
    }
}

unsigned char __fastcall__ is(const char *word, const char *s)
{
    return strcmp(word, s) == 0;
}

unsigned int __fastcall__ num(const char *s)
{
    unsigned int n = 0;
    while (*s >= '0' && *s <= '9')
        n = n * 10 + (*s++ - '0');
    return n;
}

int __fastcall__ snum(const char *s)
{
    if (*s == '-')
        return -(int)num(s + 1);
    if (*s == '+')
        ++s;
    return num(s);
}

/* The final line is ERROR, a TAB and the code (then a TAB and the text) when it is one of the parlor's; a
   modem's own ERROR has no TAB. */
unsigned char __fastcall__ err_is(const char *f, const char *code)
{
    return f[5] == 9 && strncmp(f + 6, code, strlen(code)) == 0;
}

/* "ERROR code [text]" -> the text, after the "wait=N " it may start with, or the code when there is no text. */
char *__fastcall__ err_text(char *f)
{
    static char *code, *t;
    code = strchr(f, 9);
    if (!code)
        return f;
    t = strchr(++code, 9);
    if (!t)
        return code;
    if (strncmp(++t, "wait=", 5) == 0) {
        t = strchr(t, ' ');
        t = t ? t + 1 : "";
    }
    return *t ? t : code;
}
