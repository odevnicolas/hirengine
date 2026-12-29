# Sourced by build.sh and test.sh: the three C++ files need these few names of the standard library, which the console
# toolkit does not have.
mkdir -p /tmp/std
echo "#include <string.h>
namespace std { using ::memcpy; using ::memset; }" > /tmp/std/cstring
echo "#include <stdint.h>" > /tmp/std/cstdint
echo "#include <stdint.h>
namespace std { template <typename T> struct numeric_limits {
static constexpr bool neg = T(-1) < T(0);
static constexpr T max() { return neg ? T((uint64_t(1) << (sizeof(T) * 8 - 1)) - 1) : T(-1); }
static constexpr T min() { return neg ? T(-max() - 1) : T(0); }
}; }" > /tmp/std/limits
cxx="-std=c++20 -O2 -w -fno-exceptions -fno-rtti -nostdinc++ -isystem /tmp/std -Iterceiros"
moved="hde64 hotpatch x64_relocator"
