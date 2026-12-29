#ifndef UC_CORE_VERSION_H
#define UC_CORE_VERSION_H

// What this build of the program is called, in one place: the title bar, the log, the program
// file's properties and the name of a release's zip (tools/package.ps1 reads it from here) all
// go by it. Betas are numbered from 0: "Beta-0", "Beta-1", and so on.
//
// (Only #defines, and no #pragma: the resource compiler reads this file as well.)
#define UC_VERSION "Beta-0"

// Where "Report a problem" sends the user's browser: the public repository's forms for
// reporting. The program itself sends nothing anywhere.
#define UC_REPORT_URL "https://github.com/Tropism/unbridled-chaos-public/issues/new/choose"

// The program's icon among its resources (src/shell/app.rc).
#define UC_ICON_RESOURCE 1

#endif
