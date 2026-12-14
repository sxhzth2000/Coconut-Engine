#pragma once
#include "runtime\resource\res_type\components\reflection_test_component.h"

namespace Coconut{
    template<>
    Json Serializer::write(const ReflectionTestComponent& instance);
    template<>
    ReflectionTestComponent& Serializer::read(const Json& json_context, ReflectionTestComponent& instance);
}//namespace Coconut

