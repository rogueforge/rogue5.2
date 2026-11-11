/*
 * File for the fun ends
 * Death or a total win
 *
 * @(#)rip.c	4.28 (Berkeley) 4/12/82
 */

#include <curses.h>
#include <time.h>
#include <signal.h>
#include <sys/types.h>
#include <sys/resource.h>
#include <sys/time.h>
#include <pwd.h>
#include <fcntl.h>
#include <term.h>
#include "rogue.h"

static char *rip[] = {
"                       __________",
"                      /          \\",
"                     /    REST    \\",
"                    /      IN      \\",
"                   /     PEACE      \\",
"                  /                  \\",
"                  |                  |",
"                  |                  |",
"                  |   killed by a    |",
"                  |                  |",
"                  |       1980       |",
"                 *|     *  *  *      | *",
"         ________)/\\\\_//(\\/(/\\)/\\//\\/|_)_______",
    0
};

/*
 * score:
 *	Figure score and post it.
 */
/*
 * leave_screen:
 *	Show the prompt for return where the cursor is, as the game
 *	once printed it, wait for return and then leave curses.  On a
 *	terminal with a screen of its own for curses, endwin() takes the
 *	last screen of the game away, the tombstone with it, so the game
 *	waits before it.  An interrupt is ignored and a stop goes to
 *	curses while it waits, as in play.
 */
static
leave_screen()
{
    register int (*oint)();
#ifdef SIGTSTP
    register int (*otstp)();
    extern int (*tstp_handler)();
#endif
    char c;

    oint = signal(SIGINT, SIG_IGN);
#ifdef SIGTSTP
    otstp = signal(SIGTSTP, tstp_handler);
#endif
    addstr("[Press return to continue]");
    refresh();
    while (read(0, &c, 1) == 1 && c != '\n' && c != '\r')
	continue;
    endwin();
    signal(SIGINT, oint);
#ifdef SIGTSTP
    signal(SIGTSTP, otstp);
#endif
}

/* VARARGS2 */
score(amount, flags, monst)
int amount, flags;
char monst;
{
    register struct sc_ent *scp;
    register int i;
    register struct sc_ent *sc2;
    register FILE *outf;
    register char *killer, *why = NULL;
    register int prflags = 0;
    register int uid;
    bool locked = TRUE;
    extern int (*tstp_handler)();
    register int (*oquit)();

    static struct sc_ent {
	char sc_name[MAXSTR];
	unsigned int sc_flags;
	unsigned int sc_uid;
	unsigned short sc_monster;
	unsigned short sc_score;
	unsigned short sc_level;
    } top_ten[10];
    static char *reason[] = {
	"killed",
	"quit",
	"A total winner",
    };
    int	endit();
    bool inscr, norec;
    sigset_t hold;

    sigemptyset(&hold);		/* these wait until the table is written */
    sigaddset(&hold, SIGHUP);
    sigaddset(&hold, SIGTERM);
    if (flags != -1)
	sigprocmask(SIG_BLOCK, &hold, (sigset_t *) NULL);
    norec = !rg_result(amount, flags, monst);
    start_score();

    inscr = flags != -1;		/* the last screen is still up */
#ifdef WIZARD
    if (inscr && wizard)
    {
	endwin();
	inscr = FALSE;
    }
#endif
    if (norec)		/* said before the prompt, on the screen if it is up */
	if (inscr)
	    addstr("Sorry, no record of this game could be written.  ");
	else
	    printf("Sorry, no record of this game could be written.\n");

    if (fd < 0 || (outf = fdopen(fd, "w")) == NULL)
    {
	if (flags != -1)
	    sigprocmask(SIG_UNBLOCK, &hold, (sigset_t *) NULL);
	if (inscr)
	    leave_screen();
	return;
    }

    for (scp = top_ten; scp < &top_ten[10]; scp++)
    {
	scp->sc_score = 0;
	for (i = 0; i < MAXSTR; i++)
	    scp->sc_name[i] = rnd(255);
	scp->sc_flags = RN;
	scp->sc_level = RN;
	scp->sc_monster = RN;
	scp->sc_uid = RN;
    }

    signal(SIGINT, SIG_DFL);
#ifdef SIGWINCH
    signal(SIGWINCH, SIG_IGN);
#endif
#ifdef SIGTSTP
    signal(SIGTSTP, tstp_handler == (int (*)()) SIG_IGN ? SIG_IGN : SIG_DFL);
#endif
#ifdef WIZARD
    if (wizard)
    {
	if (flags != -1)	/* not held while waiting for return */
	    sigprocmask(SIG_UNBLOCK, &hold, (sigset_t *) NULL);
	printf("[Press return to continue]");
	fflush(stdout);
	if (fgets(prbuf, MAXSTR, stdin) == NULL)
	    prbuf[0] = '\0';
	prbuf[strcspn(prbuf, "\n")] = '\0';
	if (flags != -1)
	    sigprocmask(SIG_BLOCK, &hold, (sigset_t *) NULL);
    }
    if (wizard)
	if (strcmp(prbuf, "names") == 0)
	    prflags = 1;
	else if (strcmp(prbuf, "edit") == 0)
	    prflags = 2;
#endif
    if (flags != -1)		/* scored before it can be cut short */
    {
	signal(SIGINT, SIG_IGN);
	oquit = signal(SIGQUIT, SIG_IGN);
    }
    if (prflags == 2)		/* an edit writes the table as well */
	locked = lock_score();
    if (!noscore)
	locked = lock_score();	/* closing the file lets it go */
    i = encread((char *) top_ten, sizeof top_ten, fd);
    if (i < 0 && locked)
    {
	locked = FALSE;
	why = "could not be read";
    }
    for (scp = sc2 = top_ten; scp < &top_ten[10]; scp++)
	if ((char *) (scp + 1) - (char *) top_ten <= i && scp->sc_score != 0
	    && scp->sc_flags <= 2)
		*sc2++ = *scp;
    while (sc2 < &top_ten[10])
	sc2++->sc_score = 0;
    /*
     * Insert her in list if need be
     */
    sc2 = NULL;
    if (amount > (unsigned short) ~0)
	amount = (unsigned short) ~0;
    if (!noscore && locked)
    {
	uid = getuid();
	for (scp = top_ten; scp < &top_ten[10]; scp++)
	    if (amount > scp->sc_score)
		break;
	    else if (flags != 2 && scp->sc_uid == uid && scp->sc_flags != 2)
		scp = &top_ten[10];	/* only one score per nowin uid */
	if (scp < &top_ten[10])
	{
	    if (flags != 2)
		for (sc2 = scp; sc2 < &top_ten[9]; sc2++)
		{
		    if (sc2->sc_uid == uid && sc2->sc_flags != 2)
			break;
		}
	    else
		sc2 = &top_ten[9];
	    while (sc2 > scp)
	    {
		*sc2 = sc2[-1];
		sc2--;
	    }
	    scp->sc_score = amount;
	    strncpy(scp->sc_name, whoami, MAXSTR);
	    scp->sc_flags = flags;
	    if (flags == 2)
		scp->sc_level = max_level;
	    else
		scp->sc_level = level;
	    scp->sc_monster = monst;
	    scp->sc_uid = uid;
	    sc2 = scp;
	}
    }
    if (prflags != 2)
	put_scores((char *) top_ten, sizeof top_ten, outf, sc2 != NULL);
    if (flags != -1)
    {
	signal(SIGINT, SIG_DFL);
	signal(SIGQUIT, oquit);
	sigprocmask(SIG_UNBLOCK, &hold, (sigset_t *) NULL);
    }
    if (inscr)
	leave_screen();
    /*
     * Print the list
     */
    if (!noscore && !locked)
	printf("\nThe score file %s, and this score is not in it.\n",
	    why == NULL ? "was kept locked" : why);
    printf("\nTop Ten Rogueists:\nRank\tScore\tName\n");
    for (scp = top_ten; scp < &top_ten[10]; scp++)
    {
	int _putchar();

	if (scp->sc_score) {
	    scp->sc_name[MAXSTR - 1] = '\0';
	    for (i = 0; scp->sc_name[i] != '\0'; i++)
		if (scp->sc_name[i] < ' ' || scp->sc_name[i] > '~')
		    scp->sc_name[i] = '?';
	    if (sc2 == scp && tigetstr("smso") != NULL)
		putp(tigetstr("smso"));
	    printf("%d\t%d\t%s: %s on level %d", (int) (scp - top_ten) + 1,
		scp->sc_score, scp->sc_name, reason[scp->sc_flags],
		scp->sc_level);
	    if (scp->sc_flags == 0)
		printf(" by %s", killname((char) scp->sc_monster, TRUE));
	    if (prflags == 1)
	    {
		struct passwd *pp, *getpwuid();

		if ((pp = getpwuid(scp->sc_uid)) == NULL)
		    printf(" (%d)", scp->sc_uid);
		else
		    printf(" (%s)", pp->pw_name);
		putchar('\n');
	    }
	    else if (prflags == 2)
	    {
		fflush(stdout);
		if (fgets(prbuf, MAXSTR, stdin) == NULL)
		    prbuf[0] = '\0';
		else if (prbuf[strcspn(prbuf, "\n")] == '\0')
		    while ((i = getchar()) != '\n' && i != EOF)
			continue;
		if (prbuf[0] == 'd')
		{
		    for (sc2 = scp; sc2 < &top_ten[9]; sc2++)
			*sc2 = *(sc2 + 1);
		    top_ten[9].sc_score = 0;
		    for (i = 0; i < MAXSTR; i++)
			top_ten[9].sc_name[i] = rnd(255);
		    top_ten[9].sc_flags = RN;
		    top_ten[9].sc_level = RN;
		    top_ten[9].sc_monster = RN;
		    scp--;
		}
	    }
	    else
		printf(".\n");
	    if (sc2 == scp && tigetstr("rmso") != NULL)
		putp(tigetstr("rmso"));
	}
	else
	    break;
    }
    if (prflags == 2)
	put_scores((char *) top_ten, sizeof top_ten, outf,
	    sc2 != NULL && locked);
}

/*
 * lock_score:
 *	Lock the score file, waiting up to LOCKWAIT seconds for a game
 *	that has it locked, and return TRUE if it is locked now.  A game
 *	that is stopped keeps its lock for as long as it is stopped, and
 *	a lock cannot be taken from it.  The table is not written without
 *	the lock: score() leaves the score out, and says so.
 *
 *	lockf() gives the lock to the games that wait for it one at a
 *	time, in turn, and an alarm ends the wait.  Games that looked for
 *	the lock now and again would give up together and write over each
 *	other's scores.  The alarm goes off again every second after the
 *	first, in case that came before the wait had begun.
 */
#define LOCKWAIT	10

static
lock_late(sig)
int sig;
{
}

lock_score()
{
    struct sigaction sa, osa;
    struct itimerval it;
    sigset_t set;
    bool locked;

    sa.sa_handler = lock_late;		/* which does not start lockf() again */
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;
    sigaction(SIGALRM, &sa, &osa);
    sigemptyset(&set);			/* the game may have been started */
    sigaddset(&set, SIGALRM);		/* with the alarm held back */
    sigprocmask(SIG_UNBLOCK, &set, (sigset_t *) NULL);
    it.it_value.tv_sec = LOCKWAIT;
    it.it_interval.tv_sec = 1;
    it.it_value.tv_usec = it.it_interval.tv_usec = 0;
    setitimer(ITIMER_REAL, &it, (struct itimerval *) NULL);
    locked = lockf(fd, F_LOCK, 0L) == 0;
    it.it_value.tv_sec = it.it_interval.tv_sec = 0;
    setitimer(ITIMER_REAL, &it, (struct itimerval *) NULL);
    sigaction(SIGALRM, &osa, (struct sigaction *) NULL);
    return locked;
}

/*
 * put_scores:
 *	Update the list file: write the table back over the score file
 *	if it has changed, and close it, which unlocks it.
 */
put_scores(table, size, outf, changed)
char *table;
unsigned int size;
FILE *outf;
int changed;
{
    register int (*fp)();
    struct rlimit lim;
    sigset_t set, oset;

    if (getrlimit(RLIMIT_FSIZE, &lim) == 0 && lim.rlim_cur < size)
	changed = FALSE;
    if (changed)
    {
	fseek(outf, 0L, 0);
	fp = signal(SIGINT, SIG_IGN);
	sigfillset(&set);
	sigprocmask(SIG_BLOCK, &set, &oset);
	encwrite(table, size, outf);
	fflush(outf);
	sigprocmask(SIG_SETMASK, &oset, (sigset_t *) NULL);
	signal(SIGINT, fp);
    }
    fclose(outf);
}

/*
 * death:
 *	Do something really fun when he dies
 */
death(monst)
register char monst;
{
    register char **dp = rip, *killer;
    register struct tm *lt;
    time_t date;
    char buf[MAXSTR];
    struct tm *localtime();

    signal(SIGINT, SIG_IGN);
    purse -= purse / 10;
    signal(SIGINT, leave);
    time(&date);
    lt = localtime(&date);
    clear();
    move(8, 0);
    while (*dp)
	printw("%s\n", *dp++);
    mvaddstr(14, 28-((strlen(whoami)+1)/2), whoami);
    sprintf(buf, "%d Au", purse);
    mvaddstr(15, 28-((strlen(buf)+1)/2), buf);
    killer = killname(monst, FALSE);
    mvaddstr(17, 28-((strlen(killer)+1)/2), killer);
    if (monst == 's')
	mvaddch(16, 32, ' ');
    else
	mvaddstr(16, 33, vowelstr(killer));
    sprintf(prbuf, "%4d", 1900 + lt->tm_year);
    mvaddstr(18, 26, prbuf);
    move(LINES-1, 0);
    refresh();
    score(purse, 0, monst);
    exit(0);
}

/*
 * total_winner:
 *	Code for a winner
 */
int endsig;

static void
endwait(sig)
int sig;
{
    endsig = sig;
}

total_winner()
{
    register THING *obj;
    register int worth;
    register char c;
    register int oldpurse;
    struct sigaction sa, ohup, oterm;

    clear();
    standout();
    addstr("                                                               \n");
    addstr("  @   @               @   @           @          @@@  @     @  \n");
    addstr("  @   @               @@ @@           @           @   @     @  \n");
    addstr("  @   @  @@@  @   @   @ @ @  @@@   @@@@  @@@      @  @@@    @  \n");
    addstr("   @@@@ @   @ @   @   @   @     @ @   @ @   @     @   @     @  \n");
    addstr("      @ @   @ @   @   @   @  @@@@ @   @ @@@@@     @   @     @  \n");
    addstr("  @   @ @   @ @  @@   @   @ @   @ @   @ @         @   @  @     \n");
    addstr("   @@@   @@@   @@ @   @   @  @@@@  @@@@  @@@     @@@   @@   @  \n");
    addstr("                                                               \n");
    addstr("     Congratulations, you have made it to the light of day!    \n");
    standend();
    addstr("\nYou have joined the elite ranks of those who have escaped the\n");
    addstr("Dungeons of Doom alive.  You journey home and sell all your loot at\n");
    addstr("a great profit and are admitted to the fighters guild.\n");
    mvaddstr(LINES - 1, 0, "--Press space to continue--");
    refresh();
    signal(SIGQUIT, SIG_IGN);	/* endit() would not score the win */
    sa.sa_handler = endwait;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;
    sigaction(SIGHUP, &sa, &ohup);
    sigaction(SIGTERM, &sa, &oterm);
    rg_space();
    sigaction(SIGHUP, &ohup, NULL);
    sigaction(SIGTERM, &oterm, NULL);
    if (endsig != 0)
    {
	close(0);
	open("/dev/null", O_RDONLY);
    }
    clear();
    mvaddstr(0, 0, "   Worth  Item");
    oldpurse = purse;
    for (c = 'a', obj = pack; obj != NULL; c++, obj = next(obj))
    {
	worth = 0;
	switch (obj->o_type)
	{
	    when FOOD:
		worth = 2 * obj->o_count;
	    when WEAPON:
		switch (obj->o_which)
		{
		    when MACE: worth = 8;
		    when SWORD: worth = 15;
		    when CROSSBOW: worth = 30;
		    when ARROW: worth = 1;
		    when DAGGER: worth = 2;
		    when TWOSWORD: worth = 75;
		    when DART: worth = 1;
		    when BOW: worth = 15;
		    when BOLT: worth = 1;
		    when SPEAR: worth = 5;
		}
		worth *= 3 * (obj->o_hplus + obj->o_dplus) + obj->o_count;
		obj->o_flags |= ISKNOW;
	    when ARMOR:
		switch (obj->o_which)
		{
		    when LEATHER: worth = 20;
		    when RING_MAIL: worth = 25;
		    when STUDDED_LEATHER: worth = 20;
		    when SCALE_MAIL: worth = 30;
		    when CHAIN_MAIL: worth = 75;
		    when SPLINT_MAIL: worth = 80;
		    when BANDED_MAIL: worth = 90;
		    when PLATE_MAIL: worth = 150;
		}
		worth += (9 - obj->o_ac) * 100;
		worth += (10 * (a_class[obj->o_which] - obj->o_ac));
		obj->o_flags |= ISKNOW;
	    when SCROLL:
		worth = s_magic[obj->o_which].mi_worth;
		worth *= obj->o_count;
		if (!s_know[obj->o_which])
		    worth /= 2;
		s_know[obj->o_which] = TRUE;
	    when POTION:
		worth = p_magic[obj->o_which].mi_worth;
		worth *= obj->o_count;
		if (!p_know[obj->o_which])
		    worth /= 2;
		p_know[obj->o_which] = TRUE;
	    when RING:
		worth = r_magic[obj->o_which].mi_worth;
		if (obj->o_which == R_ADDSTR || obj->o_which == R_ADDDAM ||
		    obj->o_which == R_PROTECT || obj->o_which == R_ADDHIT)
			if (obj->o_ac > 0)
			    worth += obj->o_ac * 100;
			else
			    worth = 10;
		if (!(obj->o_flags & ISKNOW))
		    worth /= 2;
		obj->o_flags |= ISKNOW;
		r_know[obj->o_which] = TRUE;
	    when STICK:
		worth = ws_magic[obj->o_which].mi_worth;
		worth += 20 * obj->o_charges;
		if (!(obj->o_flags & ISKNOW))
		    worth /= 2;
		obj->o_flags |= ISKNOW;
		ws_know[obj->o_which] = TRUE;
	    when AMULET:
		worth = 1000;
	}
	if (worth < 0)
	    worth = 0;
	mvprintw(c - 'a' + 1, 0, "%c) %5d  %s", c, worth, inv_name(obj, FALSE));
	purse += worth;
    }
    mvprintw(c - 'a' + 1, 0,"   %5d  Gold Pieces          ", oldpurse);
    refresh();
    score(purse, 2, 0);
    exit(endsig == SIGTERM ? 1 : 0);
}

/*
 * killname:
 *	Convert a code to a monster name
 */
char *
killname(monst, doart)
register char monst;
bool doart;
{
    register char *sp;
    register bool article;

    sp = prbuf;
    article = TRUE;
    switch (monst)
    {
	when 'a':
	    sp = "arrow";
	when 'b':
	    sp = "bolt";
	when 'd':
	    sp = "dart";
	when 's':
	    sp = "starvation";
	    article = FALSE;
	otherwise:
	    if (monst >= 'A' && monst <= 'Z')
		sp = monsters[monst-'A'].m_name;
	    else
	    {
		sp = "God";
		article = FALSE;
	    }
    }
    if (doart && article)
	sprintf(prbuf, "a%s ", vowelstr(sp));
    else
	prbuf[0] = '\0';
    strcat(prbuf, sp);
    return prbuf;
}
