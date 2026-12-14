#pragma once
#include "runtime\resource\res_type\components\render_components.h"

namespace Coconut{
    template<>
    Json Serializer::write(const VisibilityComponent& instance);
    template<>
    VisibilityComponent& Serializer::read(const Json& json_context, VisibilityComponent& instance);
}//namespace Coconut

