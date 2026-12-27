#pragma once
#include "runtime/core/meta/reflection/reflection.h"
#include "_generated/serializer/all_serializer.h"
#include "_generated\reflection\static_mesh_component.reflection.gen.h"
#include "_generated\reflection\pbr_material_component.reflection.gen.h"
#include "_generated\reflection\reflection_test_component.reflection.gen.h"
#include "_generated\reflection\meta_example.reflection.gen.h"
#include "_generated\reflection\light_component.reflection.gen.h"
#include "_generated\reflection\player.reflection.gen.h"
#include "_generated\reflection\camera_component.reflection.gen.h"
#include "_generated\reflection\texture_ref_component.reflection.gen.h"
#include "_generated\reflection\name_component.reflection.gen.h"
#include "_generated\reflection\transform_component.reflection.gen.h"
#include "_generated\reflection\render_components.reflection.gen.h"
#include "_generated\reflection\rigid_body_component.reflection.gen.h"

namespace Coconut{
namespace Reflection{
    void TypeMetaRegister::metaRegister(){
        TypeWrappersRegister::StaticMeshComponent();
        TypeWrappersRegister::PbrMaterialComponent();
        TypeWrappersRegister::ReflectionTestComponent();
        TypeWrappersRegister::MetaExample();
        TypeWrappersRegister::LightComponent();
        TypeWrappersRegister::Player();
        TypeWrappersRegister::CameraComponent();
        TypeWrappersRegister::TextureRefComponent();
        TypeWrappersRegister::NameComponent();
        TypeWrappersRegister::TransformComponent();
        TypeWrappersRegister::RenderComponents();
        TypeWrappersRegister::RigidBodyComponent();
    }
}
}

