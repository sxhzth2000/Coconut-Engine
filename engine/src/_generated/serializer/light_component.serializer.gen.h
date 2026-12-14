#pragma once
#include "runtime\resource\res_type\components\light_component.h"

namespace Coconut{
    template<>
    Json Serializer::write(const LightComponent& instance);
    template<>
    LightComponent& Serializer::read(const Json& json_context, LightComponent& instance);
    template<>
    Json Serializer::write(const AmbientLightComponent& instance);
    template<>
    AmbientLightComponent& Serializer::read(const Json& json_context, AmbientLightComponent& instance);
}//namespace Coconut

