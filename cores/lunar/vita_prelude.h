/* SPDX-License-Identifier: MIT */
/* Force-included (-include) in every Lunar Modulator source built for the Vita with arm-none-eabi-gcc and newlib:
 * newlib makes int32_t a long there, where msfa (and clang, and the Vita's own SDK) take it as an int; the two
 * spellings then fail to match in C++. As VitaSDK does: 32-bit types are int. */
#undef __INT32_TYPE__
#define __INT32_TYPE__ int
#undef __UINT32_TYPE__
#define __UINT32_TYPE__ unsigned int
#undef __INT_LEAST32_TYPE__
#define __INT_LEAST32_TYPE__ int
#undef __UINT_LEAST32_TYPE__
#define __UINT_LEAST32_TYPE__ unsigned int
