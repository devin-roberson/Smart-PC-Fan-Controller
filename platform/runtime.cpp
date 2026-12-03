// C++ runtime support the CCS project needs because it links newlib (c, m,
// gcc, rdimon) but not libstdc++/libsupc++. Same approach as Lab 5.
// Function-local statics need no guard functions: CCS compiles C++ with
// -fno-threadsafe-statics.

// GCC 15 enables _GLIBCXX_ASSERTIONS in unoptimized builds, so std::array and
// std::span bounds checks call this. A failed check halts here: pause the
// debugger and inspect the call stack.
namespace std {
[[noreturn]] void __glibcxx_assert_fail(char const*, int, char const*, char const*) noexcept
{
    __asm volatile("cpsid i");
    while (true) {
    }
}
}  // namespace std

// Called if a pure virtual function is ever invoked through a partly
// constructed or destroyed object.
extern "C" [[noreturn]] void __cxa_pure_virtual()
{
    __asm volatile("cpsid i");
    while (true) {
    }
}
