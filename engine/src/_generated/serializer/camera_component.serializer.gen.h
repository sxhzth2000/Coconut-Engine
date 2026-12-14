#pragma once
#include "runtime\resource\res_type\components\camera_component.h"

namespace Coconut{
    template<>
    Json Serializer::write(const CameraComponent& instance);
    template<>
    CameraComponent& Serializer::read(const Json& json_context, CameraComponent& instance);
}//namespace Coconut

