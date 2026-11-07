#include <__format/functions.hpp>

static void test() {
    throw 1;
}

extern "C" int main() {

    try {
        test();
    } catch (void*) { return 2; } catch (long i) {
        return i;
    }

    return 0;
}
