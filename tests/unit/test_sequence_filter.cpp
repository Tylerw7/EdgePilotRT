#include "check.hpp"
#include "edgepilot/sequence_filter.hpp"

using edgepilot::SequenceFilter;
using V = SequenceFilter::Verdict;

int main() {
    SequenceFilter f;
    CHECK(f.check(1, true) == V::Accept);    // first message
    CHECK(f.check(2, false) == V::Accept);   // newer
    CHECK(f.check(2, false) == V::Reject);   // duplicate
    CHECK(f.check(1, false) == V::Reject);   // older, stream live
    CHECK(f.check(10, false) == V::Accept);  // gap (lost packets) is fine
    CHECK(f.check(1, true) == V::Resync);    // restart after silence
    CHECK(f.last() == 1);
    CHECK(f.check(2, false) == V::Accept);   // continues from new numbering
    std::puts("sequence filter tests passed");
    return 0;
}
