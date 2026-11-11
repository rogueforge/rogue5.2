/*
 * Various input/output functions
 *
 * @(#)io.c	4.13 (Berkeley) 2/25/82
 */

#include <curses.h>
#include <ctype.h>
#include <errno.h>
#include <signal.h>
#include <fcntl.h>
#include "rogue.h"

/*
 * msg:
 *	Display a message at the top of the screen.
 */
static char msgbuf[BUFSIZ];
static int newpos = 0;

/* VARARGS1 */
msg(char *fmt, ...)
{
    va_list ap;

    /*
     * if the string is "", just clear the line
     */
    if (*fmt == '\0')
    {
	move(0, 0);
	clrtoeol();
	mpos = 0;
	return;
    }
    /*
     * otherwise add to the message and flush it out
     */
    va_start(ap, fmt);
    doadd(fmt, ap);
    va_end(ap);
    endmsg();
}

/*
 * addmsg:
 *	Add things to the current message
 */
/* VARARGS1 */
addmsg(char *fmt, ...)
{
    va_list ap;

    va_start(ap, fmt);
    doadd(fmt, ap);
    va_end(ap);
}

/*
 * endmsg:
 *	Display a new msg (giving him a chance to see the previous one
 *	if it is up there with the --More--)
 */
endmsg()
{
    register char *sp;

    for (sp = msgbuf; *sp != '\0'; sp++)
	if (*sp < ' ' || *sp > '~')
	    *sp = '?';
    if (save_msg)
	strcpy(huh, msgbuf);
    if (mpos)
    {
	look(FALSE);
	move(0, mpos > COLS - 8 ? COLS - 8 : mpos);
	addstr("--More--");
	refresh();
	wait_for(' ');
    }
    /*
     * All messages should start with uppercase, except ones that
     * start with a pack addressing character
     */
    if (islower(msgbuf[0]) && msgbuf[1] != ')')
	msgbuf[0] = toupper(msgbuf[0]);
    if (newpos > COLS - 1)
	msgbuf[newpos = COLS - 1] = '\0';
    mvaddstr(0, 0, msgbuf);
    clrtoeol();
    mpos = newpos;
    newpos = 0;
    refresh();
}

/*
 * doadd:
 *	Perform an add onto the message buffer
 */
doadd(fmt, args)
char *fmt;
va_list args;
{
    /*
     * Do the printf into buf
     */
    vsprintf(&msgbuf[newpos], fmt, args);
    newpos = strlen(msgbuf);
}

/*
 * step_ok:
 *	Returns true if it is ok to step on ch
 */
step_ok(ch)
{
    switch (ch)
    {
	case ' ':
	case '|':
	case '-':
	    return FALSE;
	default:
	    return (!isalpha(ch));
    }
}

/*
 * readchar:
 *	Flushes stdout so that screen is up to date and then returns
 *	getchar().
 */
readchar()
{
    static char c;
    register int cnt;
    extern int (*tstp_handler)();

    fflush(stdout);
    if (rg_replay(&c))
	return c;
    cnt = 0;
#ifdef SIGTSTP
    signal(SIGTSTP, tstp_handler);
#endif
    keep_scr();
    while (read(0, &c, 1) <= 0)
	if (errno == EINTR)
	{
	    errno = 0;
	    keep_scr();
	}
	else if (cnt++ > 100)	/* if we are getting infinite EOFs */
	    auto_save(0);	/* end the game */
	else if (errno == EAGAIN)
	    fcntl(0, F_SETFL, fcntl(0, F_GETFL, 0) & ~O_NONBLOCK);
    rg_key(c);
    return c;
}

/*
 * status:
 *	Display the important stats line.  Keep the cursor where it was.
 */
status()
{
    register int oy, ox, temp;
    char buf[2*MAXSTR];
    static int hpwidth = 0, s_hungry;
    static int s_lvl, s_pur = -1, s_hp, s_ac = 0;
    static str_t s_str;
    static long s_exp = 0;
    static char *state_name[] =
    {
	"", "Hungry", "Weak", "Faint"
    };

    /*
     * If nothing has changed since the last status, don't
     * bother.
     */
    if (s_hp == pstats.s_hpt && s_exp == pstats.s_exp && s_pur == purse
	&& s_ac == (cur_armor != NULL ? cur_armor->o_ac : pstats.s_arm)
	&& s_str == pstats.s_str && s_lvl == level && s_hungry == hungry_state)
	    return;

    getyx(stdscr, oy, ox);
    if (s_hp != max_hp)
    {
	temp = s_hp = max_hp;
	for (hpwidth = 0; temp; hpwidth++)
	    temp /= 10;
    }
    move(LINES - 1, 0);
    sprintf(buf, "Level: %d  Gold: %-5d  Hp: %*d(%*d)  Str: %2d(%d)  Ac: %-2d  Exp: %d/%ld  %s",
	    level, purse, hpwidth, pstats.s_hpt, hpwidth, max_hp, pstats.s_str,
	    max_stats.s_str,
	    cur_armor != NULL ? cur_armor->o_ac : pstats.s_arm, pstats.s_lvl,
	    pstats.s_exp, state_name[hungry_state]);
    printw("%.*s", COLS, buf);

    clrtoeol();
    /*
     * Save old status
     */
    s_lvl = level;
    s_pur = purse;
    s_hp = pstats.s_hpt;
    s_str = pstats.s_str;
    s_exp = pstats.s_exp;
    s_ac = (cur_armor != NULL ? cur_armor->o_ac : pstats.s_arm);
    s_hungry = hungry_state;
    move(oy, ox);
}

/*
 * wait_for
 *	Sit around until the guy types the right key
 */
wait_for(ch)
register char ch;
{
    register char c;

    if (ch == '\n')
	while ((c = readchar()) != '\n' && c != '\r')
	    continue;
    else
	while (readchar() != ch)
	    continue;
}

/*
 * show_win:
 *	Function used to display a window and wait before returning
 */
show_win(scr, message)
register WINDOW *scr;
char *message;
{
    mvwaddstr(scr, 0, 0, message);
    touchwin(scr);
    wmove(scr, hero.y, hero.x);
    wrefresh(scr);
    wait_for(' ');
    clearok(curscr, TRUE);
    touchwin(stdscr);
}

/*
 * keep_scr:
 *	A curses that goes by the window is left with a screen of the
 *	wrong size when the window changes, and makes it over, empty,
 *	when the game comes back from a shell or from being stopped.
 *	Keep the library's screen the size of the window, but no
 *	smaller than the game's, keep a copy of what is on it, and put
 *	that back whenever the screen has been made over.  ncurses
 *	keeps what is on its screen when it changes its size, and
 *	there this does nothing.  LINES and COLS are the library's
 *	own from here on.
 */
#undef LINES
#undef COLS

keep_scr()
{
    static int ky, kx;
    register int y, x;

#ifdef NCURSES_VERSION
    return;
#endif
    if (kw == NULL)
    {
	kw = newwin(rg_lines, rg_cols, 0, 0);
	getmaxyx(stdscr, ky, kx);
    }
    if (LINES < rg_lines)
	LINES = rg_lines;
    if (COLS < rg_cols)
	COLS = rg_cols;
    getmaxyx(curscr, y, x);
    if (y != LINES || x != COLS)
    {
	wresize(curscr, LINES, COLS);
	wresize(stdscr, LINES, COLS);
	ky = 0;
    }
    getmaxyx(stdscr, y, x);
    if (y == ky && x == kx)
	overwrite(stdscr, kw);
    else
    {
	overwrite(kw, stdscr);
	clearok(curscr, TRUE);
	refresh();
	ky = y;
	kx = x;
    }
}
