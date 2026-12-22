/* port_files.c - see port_files.h */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "port_files.h"

/* one file per issue that tells its folder */
static const struct { const char *issue, *marker; } issues[] = {
    { "29a-1",   "29ADATA3.DAT" }, { "29a-2", "INTRODT1.DAT" }, { "29a-3", "29ADATA3.DAT" },
    { "29a-4",   "29A-4.IDX" },    { "29a-5", "29A-5.IDX" },    { "29a-6", "29A-6.IDX" },
    { "29a-7fe", "29A-7.IDX" },    { "29a-8", "29A-8.IDX" }
};

const char *port_program_folder(void)
{
    static char folder[MAX_PATH];

    if (folder[0] == '\0') {
        GetModuleFileNameA(NULL, folder, sizeof folder);
        folder[sizeof folder - 1] = '\0';
        if (strrchr(folder, '\\') != NULL)
            strrchr(folder, '\\')[1] = '\0';
    }
    return folder;
}

void port_enter_issue_folder(void)
{
    char issue[MAX_PATH], path[MAX_PATH * 2];
    char *name;
    int i;

    strcpy(issue, port_program_folder());
    issue[strlen(issue) - 1] = '\0';
    name = strrchr(issue, '\\');
    if (name == NULL)
        return;
    name++;
    for (i = 0; i < sizeof issues / sizeof issues[0]; i++) {
        if (_stricmp(name, issues[i].issue) != 0)
            continue;
        if (GetFileAttributesA(issues[i].marker) != INVALID_FILE_ATTRIBUTES)
            return;
        /* next to the program (a copy of the issue), then the magazine beside the sources */
        _snprintf(path, sizeof path, "%s%s", port_program_folder(), issues[i].marker);
        if (GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES) {
            SetCurrentDirectoryA(port_program_folder());
            return;
        }
        _snprintf(path, sizeof path, "%s..\\..\\..\\%s", port_program_folder(), issues[i].issue);
        SetCurrentDirectoryA(path);
        return;
    }
}

int port_run_program(const char *exe_name, const char *arguments)
{
    char command[1024];
    STARTUPINFOA startup;
    PROCESS_INFORMATION process;
    DWORD code = 0;

    _snprintf(command, sizeof command, "\"%s%s\" %s", port_program_folder(), exe_name, arguments);
    command[sizeof command - 1] = '\0';
    ZeroMemory(&startup, sizeof startup);
    startup.cb = sizeof startup;
    if (!CreateProcessA(NULL, command, NULL, NULL, FALSE, 0, NULL, NULL, &startup, &process))
        return -1;
    AllowSetForegroundWindow(process.dwProcessId);
    WaitForSingleObject(process.hProcess, INFINITE);
    GetExitCodeProcess(process.hProcess, &code);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return (int)code;
}
