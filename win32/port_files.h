/* port_files.h - finds the magazine's data files and starts the other programs of an issue */
#ifndef PORT_FILES_H
#define PORT_FILES_H

/* Makes the issue's folder current.  The program sits in <src>/build/<issue>/; unless the current
 * folder already has the data, <src>/../<issue>/ is used. */
void port_enter_issue_folder(void);
const char *port_program_folder(void);          /* folder of the running .exe, with a backslash */

/* Runs another program of the same build folder and waits; returns its exit code, -1 = not started. */
int  port_run_program(const char *exe_name, const char *arguments);
#endif
