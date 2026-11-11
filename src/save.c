/*
 * save and restore routines
 *
 * @(#)save.c	4.15 (Berkeley) 5/10/82
 */

#include <curses.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <signal.h>
#include <fcntl.h>
#include "rogue.h"

typedef struct stat STAT;

extern char version[], encstr[], *strerror();
#include <errno.h>

STAT sbuf;

/*
 * save_it:
 *	Ask where to save the game, and save it
 */
save_it()
{
    register FILE *savef;
    register int c;
    char buf[MAXSTR];

    /*
     * get file name
     */
    mpos = 0;
over:
    if (file_name[0] != '\0')
    {
	for (;;)
	{
	    msg("save file (%s)? ", file_name);
	    c = readchar();
	    mpos = 0;
	    if (c == ESCAPE)
	    {
		msg("");
		return FALSE;
	    }
	    else if (c == 'n' || c == 'N' || c == 'y' || c == 'Y')
		break;
	    else
		msg("please answer Y or N");
	}
	if (c == 'y' || c == 'Y')
	{
	    strcpy(buf, file_name);
	    goto gotfile;
	}
    }

    do
    {
	mpos = 0;
	msg("file name: ");
	buf[0] = '\0';
	if (get_str(buf, stdscr) == QUIT)
	{
quit:
	    msg("");
	    return FALSE;
	}
	if (buf[0] == '~' && strlen(home) + strlen(buf) < sizeof buf)
	{
	    strcpy(prbuf, buf[1] == '/' ? buf + 2 : buf + 1);
	    strcpy(buf, home);		/* a file in the home directory */
	    strcat(buf, prbuf);
	}
	mpos = 0;
gotfile:
	/*
	 * test to see if the file exists
	 */
	if (stat(buf, &sbuf) >= 0)
	{
	    for (;;)
	    {
		msg("File exists.  Do you wish to overwrite it?");
		mpos = 0;
		if ((c = readchar()) == ESCAPE)
		    goto quit;
		if (c == 'y' || c == 'Y')
		    break;
		else if (c == 'n' || c == 'N')
		    goto over;
		else
		    msg("Please answer Y or N");
	    }
	    msg("file name: %s", buf);
	    if ((sbuf.st_mode & S_IFMT) == S_IFREG)
		unlink(buf);
	}
	strcpy(file_name, buf);
	c = open(file_name, O_WRONLY|O_CREAT|O_EXCL, 0400);
	if ((savef = c < 0 ? NULL : fdopen(c, "w")) == NULL)
	    msg(strerror(errno));	/* fake perror() */
    } while (savef == NULL);

    /*
     * write out encrpyted file (after a stat)
     */
    if (save_file(savef))
	return TRUE;
    c = errno;
    unlink(file_name);
    msg(strerror(c));
    return FALSE;
}

/*
 * auto_save:
 *	Automatically save a file.  This is used if a HUP signal is
 *	recieved
 */
auto_save(sig)
int sig;
{
    register FILE *savef;
    register int i;

    for (i = 0; i < NSIG; i++)
	signal(i, SIG_IGN);
    if (rg_playing())		/* a file being played back is cut short */
	rg_refuse("Sorry, saved game was not played back.");
#ifdef notdef			/* the end of the input saved the game */
    if (sig != 0)
#endif
	file_name[0] = '\0';	/* only S saves a game */
    if (stat(file_name, &sbuf) >= 0 && (sbuf.st_mode & S_IFMT) == S_IFREG)
	unlink(file_name);
    if (file_name[0] != '\0'
	&& (i = open(file_name, O_WRONLY|O_CREAT|O_EXCL, 0400)) >= 0
	&& (savef = fdopen(i, "w")) != NULL
	&& !save_file(savef))
	    unlink(file_name);
    endwin();
    exit(1);
}

/*
 * save_file:
 *	Write the saved game on the file
 */
save_file(savef)
register FILE *savef;
{
    register int y;
    register int (*sig)();

    sig = signal(SIGINT, SIG_IGN);
    move(LINES-1, 0);
    refresh();
    fstat(fileno(savef), &sbuf);
    y = !rg_save(savef) || ferror(savef);
    if (fclose(savef) == EOF || y)
    {
	signal(SIGINT, sig);
	return FALSE;
    }
    /*
     * close any open score file
     */
    close(fd);
    fd = -1;
    signal(SIGINT, sig);
    return TRUE;
}

/*
 * restore:
 *	Restore a saved game from a file with elaborate checks for file
 *	integrity from cheaters
 */
restore(file, envp)
register char *file;
char **envp;
{
    register int inf;
    register int (*savesig)();
    register bool syml;
    extern char **environ;
    char buf[MAXSTR], name[MAXSTR];
    STAT sbuf2;

    if (strcmp(file, "-r") == 0)
	file = strcpy(name, file_name);

#ifdef SIGTSTP
    /*
     * If a process can be suspended, this code wouldn't work
     */
    savesig = signal(SIGTSTP, SIG_IGN);
#endif

    if ((inf = open(file, O_RDONLY|O_NONBLOCK)) < 0
	|| fstat(inf, &sbuf2) < 0)
    {
	perror(file);
	return FALSE;
    }
    syml = is_symlink(file);

    fflush(stdout);
    if (encread(buf, strlen(version) + 1, inf) != strlen(version) + 1
	|| strcmp(buf, version) != 0)
    {
	printf("Sorry, saved game is out of date.\n");
	return FALSE;
    }

    lseek(inf, 0L, 0);
    if (!rg_load(inf, (long) sbuf2.st_size))
	return FALSE;
    /*
     * we do not close the file so that we will have a hold of the
     * inode for as long as possible
     */

#ifdef WIZARD
    if (0 && !wizard)
#else
    if (0)
#endif
	if (sbuf2.st_ino != sbuf.st_ino || sbuf2.st_dev != sbuf.st_dev)
	{
	    printf("Sorry, saved game is not in the same file.\n");
	    return FALSE;
	}
	else if (sbuf2.st_ctime - sbuf.st_ctime > 15)
	{
	    printf("Sorry, file has been touched, so this score won't be recorded\n");
	    noscore = TRUE;
	}
    /*
     * defeat multiple restarting from the same place
     */
#ifdef WIZARD
    if (!wizard)
#endif
	if ((sbuf2.st_nlink != 1 || syml) && !rg_checking())
	{
	    printf("Cannot restore from a linked file\n");
	    return FALSE;
	}
#ifdef SIGTSTP
    signal(SIGTSTP, savesig);
#endif

    environ = envp;
    if (strlen(file) < MAXSTR)
	strcpy(file_name, file);
    srand(getpid());
    return rg_play(file, inf, sbuf2.st_mtime);
}

/*
 * encwrite:
 *	Perform an encrypted write
 */
encwrite(start, size, outf)
register char *start;
unsigned int size;
register FILE *outf;
{
    register char *ep;

    ep = encstr;

    while (size--)
    {
	putc(*start++ ^ *ep++, outf);
	if (*ep == '\0')
	    ep = encstr;
    }
}

/*
 * encread:
 *	Perform an encrypted read
 */
encread(start, size, inf)
register char *start;
unsigned int size;
register int inf;
{
    register char *ep;
    register int read_size, got = 0;

    for (read_size = 0; read_size < size; read_size += got)
	if ((got = read(inf, start + read_size, size - read_size)) <= 0)
	    break;
    if (got < 0 || read_size == 0)
	return got;

    ep = encstr;

    while (size--)
    {
	*start++ ^= *ep++;
	if (*ep == '\0')
	    ep = encstr;
    }
    return read_size;
}
