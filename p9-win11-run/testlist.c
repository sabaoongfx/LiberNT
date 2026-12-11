#define STANDALONE
#include <apitest.h>

extern void func_FrameChangeUpdateRegion(void);
extern void func_LayeredNoAttributes(void);
extern void func_NoActivateWindowPos(void);

const struct test winetest_testlist[] =
{
    { "FrameChangeUpdateRegion", func_FrameChangeUpdateRegion },
    { "LayeredNoAttributes", func_LayeredNoAttributes },
    { "NoActivateWindowPos", func_NoActivateWindowPos },
    { 0, 0 }
};
