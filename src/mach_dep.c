/*
 * Various installation dependent routines
 *
 * @(#)mach_dep.c	4.23 (Berkeley) 5/19/82
 */

/*
 * The various tuneable defines are:
 *
 *	SCOREFILE	Where/if the score file should live.
 *	MAXLOAD		What (if any) the maximum load average should be
 *			when people are playing.  If defined, then
 *		LOADAV		Should rogue define it's own routine to
 *				get the load average?
 *		NAMELIST	If so, where does the system namelist hide?
 *	MAXUSERS	What (if any) the maximum user count should be
 *			when people are playing.  If defined, then
 *		UCOUNT		Should rogue define it's own routine to
 *				count users?
 *		UTMP		If so, where does the user list hide?
 *	CHECKTIME	How often/if rogue should check during the game
 *			for high load average.
 */

#include <curses.h>
#include "extern.h"
#include <signal.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>

#ifdef SCOREFILE
static char *lockfile = "/tmp/.roguelock";
#endif

#ifdef CHECKTIME
static int num_checks;		/* times we've gone over in checkout() */
#endif
int (*tstp_handler)();		/* what a stop is to do while the game is on the screen */

/*
 * init_check:
 *	Check out too see if it is proper to play the game now
 */
char *mytty, *ttyname();
int maxusers;

init_check()
{
    if (!isatty(0))
    {
	printf("Must play from a tty.\n");
	exit(1);
    }
    mytty = ttyname(0);
#if MAXLOAD || MAXUSERS
    maxusers = strlen("012345");
    if (too_much())
    {
	printf("Sorry, %s, but the system is too loaded now.\n", whoami);
	printf("Try again later.  Meanwhile, why not enjoy a%s %s?\n",
	    vowelstr(fruit), fruit);
	if (author())
	    printf("However, since you're a good guy, it's up to you\n");
	else
	    exit(1);
    }
#endif
}

/*
 * open_score:
 *	Open up the score file for future use, and then
 *	setuid(getuid()) in case we are running setuid.
 */
open_score()
{
    register int i;
#ifdef SCOREFILE
    struct stat sbuf, sbuf2;
#endif

    while ((i = open("/dev/null", O_RDWR)) >= 0 && i < 3)
	continue;
    if (i >= 3)
	close(i);
#ifdef SCOREFILE
    if (lstat(SCOREFILE, &sbuf) < 0 || (sbuf.st_mode & S_IFMT) != S_IFREG)
	    fd = -1;
    else if (sbuf.st_nlink != 1)
    {
	fprintf(stderr, "rogue: %s has more than one name; no scores are kept\n",
	    SCOREFILE);
	fd = -1;
    }
    else if ((fd = open(SCOREFILE, O_RDWR|O_NONBLOCK|O_NOFOLLOW)) >= 0
	&& (fd < 3 || fstat(fd, &sbuf2) < 0
	|| sbuf2.st_dev != sbuf.st_dev || sbuf2.st_ino != sbuf.st_ino))
    {
	close(fd);
	fd = -1;
    }
#else
    fd = -1;
#endif
    if ((setregid(getgid(), getgid()) < 0 || setreuid(getuid(), getuid()) < 0)
	&& (getegid() != getgid() || geteuid() != getuid()))
    {
	perror("rogue");
	exit(1);
    }
    setuid(getuid());
    setgid(getgid());
}

/*
 * setup:
 *	Get starting setup for all games
 */
setup()
{
    int  auto_save(), quit(), endit(), tstp();
#ifdef CHECKTIME
    int  checkout();
    sigset_t set;
#endif

    /*
     * make sure that large terminals don't overflow the bounds
     * of the program
     */
    if (LINES > NUMLINES)
	LINES = NUMLINES;
    if (COLS > NUMCOLS)
	COLS = NUMCOLS;
    sprintf(prbuf, "%d", LINES);
    setenv("LINES", prbuf, 1);
    sprintf(prbuf, "%d", COLS);
    setenv("COLUMNS", prbuf, 1);
#ifdef NCURSES_VERSION
    resizeterm(LINES, COLS);
#endif

    signal(SIGHUP, SIG_IGN);	/* the end of the input ends the game */
#ifndef DUMP
    signal(SIGILL, auto_save);
    signal(SIGTRAP, auto_save);
    signal(SIGIOT, auto_save);
#ifdef SIGEMT
    signal(SIGEMT, auto_save);
#endif
    signal(SIGFPE, auto_save);
    signal(SIGBUS, auto_save);
    signal(SIGSEGV, auto_save);
    signal(SIGSYS, auto_save);
    signal(SIGTERM, auto_save);
#endif

#ifdef notdef
    signal(SIGINT, quit);
#else
    signal(SIGINT, SIG_IGN);
#endif
#ifndef DUMP
    signal(SIGQUIT, endit);
#endif
#ifdef SIGXFSZ
    signal(SIGXFSZ, SIG_IGN);
#endif
#ifdef CHECKTIME
    signal(SIGALRM, checkout);
    sigemptyset(&set);
    sigaddset(&set, SIGALRM);
    sigprocmask(SIG_UNBLOCK, &set, (sigset_t *) NULL);
    alarm(CHECKTIME * 60);
    num_checks = 0;
#endif
#ifdef SIGTSTP
    tstp_handler = signal(SIGTSTP, SIG_IGN);
    signal(SIGTSTP, tstp_handler);
#endif
    crmode();				/* Cbreak mode */
    noecho();				/* Echo off */
}

/*
 * start_score:
 *	Start the scoring sequence
 */
start_score()
{
#ifdef CHECKTIME
    signal(SIGALRM, SIG_IGN);
#endif
}

/*
 * is_symlink:
 *	See if the file has a symbolic link
 */
is_symlink(sp)
char *sp;
{
#ifdef S_IFLNK
    struct stat sbuf2;

    if (lstat(sp, &sbuf2) < 0)
	return FALSE;
    else
	return ((sbuf2.st_mode & S_IFMT) != S_IFREG);
#else
    return FALSE;
#endif
}

#if MAXLOAD || MAXUSERS
/*
 * too_much:
 *	See if the system is being used too much for this game
 */
too_much()
{
#ifdef MAXLOAD
    double avec[3];
#else
    register int cnt;
#endif

#ifdef MAXLOAD
    loadav(avec);
    return (avec[1] > (MAXLOAD / 10.0));
#else
    if (mytty != NULL && mytty[8] == 'd' && ucount() >= maxusers)
	return TRUE;
    return FALSE;
#endif
}

/*
 * author:
 *	See if a user is an author of the program
 */
author()
{
#ifdef WIZARD
    if (wizard)
	return TRUE;
#endif
    return FALSE;
}
#endif

#ifdef CHECKTIME
/*
 * checkout:
 *	Check each CHECKTIME seconds to see if the load is too high
 */
checkout()
{
    static char *msgs[] = {
	"The load is too high to be playing.  Please leave in %0.1f minutes",
	"Please save your game.  You have %0.1f minutes",
	"Last warning.  You have %0.1f minutes to leave",
    };
    int checktime;

    signal(SIGALRM, checkout);
    if (too_much())
    {
	if (author())
	{
	    num_checks = 1;
	    chmsg("The load is rather high, O exaulted one");
	}
	else if (num_checks++ == 3)
	    fatal("Sorry.  You took too long.  You are dead\n");
	checktime = (CHECKTIME * 60) / num_checks;
	alarm(checktime);
	chmsg(msgs[num_checks - 1], ((double) checktime / 60.0));
    }
    else
    {
	if (num_checks)
	{
	    num_checks = 0;
	    chmsg("The load has dropped back down.  You have a reprieve");
	}
	alarm(CHECKTIME * 60);
    }
}

/*
 * chmsg:
 *	checkout()'s version of msg.  If we are in the middle of a
 *	shell, do a printf instead of a msg to avoid the refresh.
 */
chmsg(fmt, arg)
char *fmt;
double arg;
{
    if (in_shell)
    {
	printf(fmt, arg);
	putchar('\n');
	fflush(stdout);
    }
    else
	msg(fmt, arg);
}
#endif

#ifdef LOADAV

#ifndef _POSIX_VERSION
#include <nlist.h>

struct nlist avenrun = {
    "_avenrun"
};
#endif

/*
 * loadav:
 *	Looking up load average in core (for system where the loadav()
 *	system call isn't defined
 */
loadav(avg)
register double *avg;
{
#ifdef _POSIX_VERSION
    int getloadavg();

    if (getloadavg(avg, 3) < 3)
	avg[0] = avg[1] = avg[2] = 0.0;
#else
    register int kmem;

    if ((kmem = open("/dev/kmem", 0)) < 0)
	goto bad;
    nlist(NAMELIST, &avenrun);
    if (avenrun.n_type == 0)
    {
bad:
	avg[0] = avg[1] = avg[2] = 0.0;
	return;
    }

    lseek(kmem, (long) avenrun.n_value, 0);
    read(kmem, (char *) avg, 3 * sizeof (double));
#endif
}
#endif

#ifdef UCOUNT
/*
 * ucount:
 *	Count number of users on the system
 */
#if defined(__OpenBSD__)
#elif defined(_POSIX_VERSION)
#include <utmpx.h>
#else
#include <utmp.h>

struct utmp buf;
#endif

ucount()
{
#if defined(__OpenBSD__)
    return 0;			/* it has no getutxent() to ask */
#elif defined(_POSIX_VERSION)
    register struct utmpx *up;
    register int count;

    count = 0;
    setutxent();
    while ((up = getutxent()) != NULL)
	if (up->ut_type == USER_PROCESS)
	    count++;
    endutxent();
    return count;
#else
    register struct utmp *up;
    register FILE *utmp;
    register int count;
    char c;

    up = &buf;
    count = 0;

    if ((utmp = fopen(UTMP, "r")) == NULL)
	return 0;

    while (fread(up, 1, sizeof (*up), utmp) > 0)
	if (buf.ut_name[0] != '\0' && buf.ut_line[3] == 'd'
	    && index("012345", (c = buf.ut_line[4])))
	    count++;
    fclose(utmp);
    return count;
#endif
}
#endif

/*
 * lock_sc:
 *	lock the score file.  If it takes too long, ask the user if
 *	they care to wait.  Return TRUE if the lock is successful.
 */
lock_sc()
{
#ifdef SCOREFILE
    register int cnt;
    static struct stat sbuf;
    time_t time();

over:
    if (creat(lockfile, 0000) > 0)
	return TRUE;
    for (cnt = 0; cnt < 5; cnt++)
    {
	sleep(1);
	if (creat(lockfile, 0000) > 0)
	    return TRUE;
    }
    if (stat(lockfile, &sbuf) < 0)
    {
	creat(lockfile, 0000);
	return TRUE;
    }
    if (time(NULL) - sbuf.st_mtime > 10)
    {
	if (unlink(lockfile) < 0)
	    return FALSE;
	goto over;
    }
    else
    {
	printf("The score file is very busy.  Do you want to wait longer\n");
	printf("for it to become free so your score can get posted?\n");
	printf("If so, type \"y\"\n");
	if (fgets(prbuf, MAXSTR, stdin) != NULL && prbuf[0] == 'y')
	    for (;;)
	    {
		if (creat(lockfile, 0000) > 0)
		    return TRUE;
		if (stat(lockfile, &sbuf) < 0)
		{
		    creat(lockfile, 0000);
		    return TRUE;
		}
		if (time(NULL) - sbuf.st_mtime > 10)
		{
		    if (unlink(lockfile) < 0)
			return FALSE;
		}
		sleep(1);
	    }
	else
	    return FALSE;
    }
#endif
}

/*
 * unlock_sc:
 *	Unlock the score file
 */
unlock_sc()
{
#ifdef SCOREFILE
    unlink(lockfile);
#endif
}

/*
 * flush_type:
 *	Flush typeahead for traps, etc.
 */
flush_type()
{
    flushinp();
}
