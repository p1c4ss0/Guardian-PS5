#include <assert.h>
#include "return_notice.h"
int main(void) {
    ReturnNotice r={0};
    assert(!returned_to_shell(&r,1,0,1));
    assert(!returned_to_shell(&r,1,9,0));
    assert(!returned_to_shell(&r,1,0,1));
    assert(!returned_to_shell(&r,1,9,0));
    assert(!returned_to_shell(&r,1,9,0));
    assert(!returned_to_shell(&r,1,0,1));
    assert(returned_to_shell(&r,1,0,1));
    assert(!returned_to_shell(&r,1,0,1));
    assert(!returned_to_shell(&r,1,0,1));
    for(int id=0;id<3;id++) {
        returned_to_shell(&r,1,9,0);
        returned_to_shell(&r,1,9,0);
        assert(!returned_to_shell(&r,id,0,0));
        assert(!returned_to_shell(&r,1,0,1));
        assert(!returned_to_shell(&r,1,0,1));
    }
    returned_to_shell(&r,1,9,0);
    returned_to_shell(&r,1,9,0);
    assert(!returned_to_shell(&r,2,0,1));
    assert(!returned_to_shell(&r,2,0,1));
}
