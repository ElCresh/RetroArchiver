/* nodll - a program that imports a DLL nobody has (ra_missing.dll), like
 * DVDAuth.exe of DiscImageCreator's official package without the Visual C++
 * runtime. The loader stops it before main: started by runner it must exit
 * with 0xC0000135 and no system box waiting for a click (tty_test). */
#include <stdio.h>

__declspec(dllimport) int ra_missing_function(void);

int main(void)
{
    printf("nodll: started, it should not have\n");
    return ra_missing_function();
}
