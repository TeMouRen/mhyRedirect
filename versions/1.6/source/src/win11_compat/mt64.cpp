#include "mt64.h"

bool mt64_init(mt64* state, uint64_t seed) {
    if (state == nullptr) return false;

    if (state->mt == nullptr)
        state->mt = static_cast<uint64_t*>(malloc(0x9C0));
    if (state->mt == nullptr)
    {
        state->initialized = 0;
        return false;
    }

    memset(state->mt, 0, 0x9C0);
    *state->mt = seed;
    state->initialized = 1;
    state->mti = 1;
    do
    {
        state->mt[state->mti] = state->mti
            + 0x5851F42D4C957F2D * (state->mt[state->mti - 1] ^ (state->mt[state->mti - 1] >> 62));
        ++state->mti;
    } while (state->mti < 312);
    return true;
}

uint64_t mt64_update(mt64* a1)
{
    int mti; // er8
    __int64 v2; // rbx
    __int64 v3; // r11
    unsigned __int64 v4; // rdx
    __int64 v5; // rdx

    static unsigned long long mag01[2] = { 0ULL, 0xB5026F5AA96619E9ULL };

    if (!a1 || !a1->initialized)
        return 0;
    mti = a1->mti;
    if (mti >= 312)
    {
        v2 = 0;
        v3 = 156;
        do
        {
            a1->mt[v2] = ((a1->mt[v2] ^ (unsigned __int64)((LODWORD(a1->mt[v2]) ^ LODWORD(a1->mt[v2 + 1])) & 0x7FFFFFFF)) >> 1) ^ a1->mt[v2 + 156] ^ mag01[a1->mt[v2 + 1] & 1];
            ++v2;
        } while (v2 < 156);
        do
        {
            a1->mt[v3] = ((a1->mt[v3] ^ (unsigned __int64)((LODWORD(a1->mt[v3]) ^ LODWORD(a1->mt[v3 + 1])) & 0x7FFFFFFF)) >> 1) ^ a1->mt[v3 - 156] ^ mag01[a1->mt[v3 + 1] & 1];
            ++v3;
        } while (v3 < 311);
        a1->mt[311] = ((a1->mt[311] ^ (unsigned __int64)((*(uint32_t*)a1->mt ^ *((uint32_t*)a1->mt + 622)) & 0x7FFFFFFF)) >> 1) ^ a1->mt[155] ^ mag01[*(uint8_t*)a1->mt & 1];
        a1->mti = 0;
        mti = 0;
    }
    v4 = a1->mt[mti];
    a1->mti = mti + 1;
    v5 = ((((v4 >> 29) & 0x555555555 ^ v4) & 0x38EB3FFFF6D3) << 17) ^ (v4 >> 29) & 0x555555555 ^ v4;
    return ((v5 & 0xFFFFFFFFFFFFBF77u) << 37) ^ v5 ^ ((((v5 & 0xFFFFFFFFFFFFBF77u) << 37) ^ v5) >> 43);
}