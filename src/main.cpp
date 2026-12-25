#include "application.hpp"

int wmain(int count, wchar_t** words) {
    return terracube::runApplication({words + 1, words + count});
}
