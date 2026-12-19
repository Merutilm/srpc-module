//
// Created by Merutilm on 11/7/26.
//

#pragma once

namespace merutilm::srpc {
    template<typename Index>
    struct Segment {
        Index remained = 0;
        Index maxCompressionSize = 0;
        size_t referenceIndexToRecover = 0;
        size_t nextChildUnitIndex = 0;
    };
}
