#include "hot_reload.h"
#ifdef EXPECT_HOT_RELOAD
static_assert(redirect::reload::testBuild(),"dedicated test build should permit opt-in");
#else
static_assert(!redirect::reload::testBuild(),"ordinary, release and NDEBUG builds must refuse reload");
#endif
int main(){}
