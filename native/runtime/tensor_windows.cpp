// Only this translation unit has /arch:AVX2. Dispatch lives in baseline code.
#if defined(_M_X64)
#include <immintrin.h>
#define SKELL_AVX_UNIT
#include "tensor_schedule.h"
namespace skell::schedule {
void windows_tile(const double* a,const double* b,double* c,Shape s){
    tiled(a,b,c,s);
}
}
#endif
