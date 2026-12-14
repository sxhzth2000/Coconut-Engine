#pragma once
#include "runtime\resource\res_type\components\texture_slot_component.h"

namespace Coconut{
    class TextureSlotComponent;
namespace Reflection{
namespace TypeFieldReflectionOparator{
    class TypeTextureSlotComponentOperator{
    public:
        static const char* getClassName(){ return "TextureSlotComponent";}
        static void* constructorWithJson(const Json& json_context){
            TextureSlotComponent* ret_instance= new TextureSlotComponent;
            Serializer::read(json_context, *ret_instance);
            return ret_instance;
        }
        static Json writeByName(void* instance){
            return Serializer::write(*(TextureSlotComponent*)instance);
        }
        // base class
        static int getTextureSlotComponentBaseClassReflectionInstanceList(ReflectionInstance* &out_list, void* instance){
            int count = 0;
            
            return count;
        }
        // fields
        static const char* getFieldName_base_color_path(){ return "base_color_path";}
        static const char* getFieldTypeName_base_color_path(){ return "std::string";}
        static void set_base_color_path(void* instance, void* field_value){ static_cast<TextureSlotComponent*>(instance)->base_color_path = *static_cast<std::string*>(field_value);}
        static void* get_base_color_path(void* instance){ return static_cast<void*>(&(static_cast<TextureSlotComponent*>(instance)->base_color_path));}
        static bool isArray_base_color_path(){ return false; }
        static const char* getFieldName_metallic_roughness_path(){ return "metallic_roughness_path";}
        static const char* getFieldTypeName_metallic_roughness_path(){ return "std::string";}
        static void set_metallic_roughness_path(void* instance, void* field_value){ static_cast<TextureSlotComponent*>(instance)->metallic_roughness_path = *static_cast<std::string*>(field_value);}
        static void* get_metallic_roughness_path(void* instance){ return static_cast<void*>(&(static_cast<TextureSlotComponent*>(instance)->metallic_roughness_path));}
        static bool isArray_metallic_roughness_path(){ return false; }
        static const char* getFieldName_normal_path(){ return "normal_path";}
        static const char* getFieldTypeName_normal_path(){ return "std::string";}
        static void set_normal_path(void* instance, void* field_value){ static_cast<TextureSlotComponent*>(instance)->normal_path = *static_cast<std::string*>(field_value);}
        static void* get_normal_path(void* instance){ return static_cast<void*>(&(static_cast<TextureSlotComponent*>(instance)->normal_path));}
        static bool isArray_normal_path(){ return false; }
        static const char* getFieldName_occlusion_path(){ return "occlusion_path";}
        static const char* getFieldTypeName_occlusion_path(){ return "std::string";}
        static void set_occlusion_path(void* instance, void* field_value){ static_cast<TextureSlotComponent*>(instance)->occlusion_path = *static_cast<std::string*>(field_value);}
        static void* get_occlusion_path(void* instance){ return static_cast<void*>(&(static_cast<TextureSlotComponent*>(instance)->occlusion_path));}
        static bool isArray_occlusion_path(){ return false; }
        static const char* getFieldName_emissive_path(){ return "emissive_path";}
        static const char* getFieldTypeName_emissive_path(){ return "std::string";}
        static void set_emissive_path(void* instance, void* field_value){ static_cast<TextureSlotComponent*>(instance)->emissive_path = *static_cast<std::string*>(field_value);}
        static void* get_emissive_path(void* instance){ return static_cast<void*>(&(static_cast<TextureSlotComponent*>(instance)->emissive_path));}
        static bool isArray_emissive_path(){ return false; }

        // methods
        
    };
}//namespace TypeFieldReflectionOparator


    void TypeWrapperRegister_TextureSlotComponent(){
        FieldFunctionTuple* field_function_tuple_base_color_path=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeTextureSlotComponentOperator::set_base_color_path,
            &TypeFieldReflectionOparator::TypeTextureSlotComponentOperator::get_base_color_path,
            &TypeFieldReflectionOparator::TypeTextureSlotComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeTextureSlotComponentOperator::getFieldName_base_color_path,
            &TypeFieldReflectionOparator::TypeTextureSlotComponentOperator::getFieldTypeName_base_color_path,
            &TypeFieldReflectionOparator::TypeTextureSlotComponentOperator::isArray_base_color_path);
        REGISTER_FIELD_TO_MAP("TextureSlotComponent", field_function_tuple_base_color_path);
        FieldFunctionTuple* field_function_tuple_metallic_roughness_path=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeTextureSlotComponentOperator::set_metallic_roughness_path,
            &TypeFieldReflectionOparator::TypeTextureSlotComponentOperator::get_metallic_roughness_path,
            &TypeFieldReflectionOparator::TypeTextureSlotComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeTextureSlotComponentOperator::getFieldName_metallic_roughness_path,
            &TypeFieldReflectionOparator::TypeTextureSlotComponentOperator::getFieldTypeName_metallic_roughness_path,
            &TypeFieldReflectionOparator::TypeTextureSlotComponentOperator::isArray_metallic_roughness_path);
        REGISTER_FIELD_TO_MAP("TextureSlotComponent", field_function_tuple_metallic_roughness_path);
        FieldFunctionTuple* field_function_tuple_normal_path=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeTextureSlotComponentOperator::set_normal_path,
            &TypeFieldReflectionOparator::TypeTextureSlotComponentOperator::get_normal_path,
            &TypeFieldReflectionOparator::TypeTextureSlotComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeTextureSlotComponentOperator::getFieldName_normal_path,
            &TypeFieldReflectionOparator::TypeTextureSlotComponentOperator::getFieldTypeName_normal_path,
            &TypeFieldReflectionOparator::TypeTextureSlotComponentOperator::isArray_normal_path);
        REGISTER_FIELD_TO_MAP("TextureSlotComponent", field_function_tuple_normal_path);
        FieldFunctionTuple* field_function_tuple_occlusion_path=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeTextureSlotComponentOperator::set_occlusion_path,
            &TypeFieldReflectionOparator::TypeTextureSlotComponentOperator::get_occlusion_path,
            &TypeFieldReflectionOparator::TypeTextureSlotComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeTextureSlotComponentOperator::getFieldName_occlusion_path,
            &TypeFieldReflectionOparator::TypeTextureSlotComponentOperator::getFieldTypeName_occlusion_path,
            &TypeFieldReflectionOparator::TypeTextureSlotComponentOperator::isArray_occlusion_path);
        REGISTER_FIELD_TO_MAP("TextureSlotComponent", field_function_tuple_occlusion_path);
        FieldFunctionTuple* field_function_tuple_emissive_path=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeTextureSlotComponentOperator::set_emissive_path,
            &TypeFieldReflectionOparator::TypeTextureSlotComponentOperator::get_emissive_path,
            &TypeFieldReflectionOparator::TypeTextureSlotComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeTextureSlotComponentOperator::getFieldName_emissive_path,
            &TypeFieldReflectionOparator::TypeTextureSlotComponentOperator::getFieldTypeName_emissive_path,
            &TypeFieldReflectionOparator::TypeTextureSlotComponentOperator::isArray_emissive_path);
        REGISTER_FIELD_TO_MAP("TextureSlotComponent", field_function_tuple_emissive_path);

        
        
        
        ClassFunctionTuple* class_function_tuple_TextureSlotComponent=new ClassFunctionTuple(
            &TypeFieldReflectionOparator::TypeTextureSlotComponentOperator::getTextureSlotComponentBaseClassReflectionInstanceList,
            &TypeFieldReflectionOparator::TypeTextureSlotComponentOperator::constructorWithJson,
            &TypeFieldReflectionOparator::TypeTextureSlotComponentOperator::writeByName);
        REGISTER_BASE_CLASS_TO_MAP("TextureSlotComponent", class_function_tuple_TextureSlotComponent);
    }
namespace TypeWrappersRegister{
    void TextureSlotComponent()
    {
        TypeWrapperRegister_TextureSlotComponent();
    }
}//namespace TypeWrappersRegister

}//namespace Reflection
}//namespace Coconut

