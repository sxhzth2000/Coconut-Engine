#pragma once
#include "runtime\resource\res_type\components\texture_ref_component.h"

namespace Coconut{
    class TextureRefComponent;
namespace Reflection{
namespace TypeFieldReflectionOparator{
    class TypeTextureRefComponentOperator{
    public:
        static const char* getClassName(){ return "TextureRefComponent";}
        static void* constructorWithJson(const Json& json_context){
            TextureRefComponent* ret_instance= new TextureRefComponent;
            Serializer::read(json_context, *ret_instance);
            return ret_instance;
        }
        static Json writeByName(void* instance){
            return Serializer::write(*(TextureRefComponent*)instance);
        }
        // base class
        static int getTextureRefComponentBaseClassReflectionInstanceList(ReflectionInstance* &out_list, void* instance){
            int count = 0;
            
            return count;
        }
        // fields
        static const char* getFieldName_base_color_index(){ return "base_color_index";}
        static const char* getFieldTypeName_base_color_index(){ return "int32_t";}
        static void set_base_color_index(void* instance, void* field_value){ static_cast<TextureRefComponent*>(instance)->base_color_index = *static_cast<int32_t*>(field_value);}
        static void* get_base_color_index(void* instance){ return static_cast<void*>(&(static_cast<TextureRefComponent*>(instance)->base_color_index));}
        static bool isArray_base_color_index(){ return false; }
        static const char* getFieldName_metallic_roughness_index(){ return "metallic_roughness_index";}
        static const char* getFieldTypeName_metallic_roughness_index(){ return "int32_t";}
        static void set_metallic_roughness_index(void* instance, void* field_value){ static_cast<TextureRefComponent*>(instance)->metallic_roughness_index = *static_cast<int32_t*>(field_value);}
        static void* get_metallic_roughness_index(void* instance){ return static_cast<void*>(&(static_cast<TextureRefComponent*>(instance)->metallic_roughness_index));}
        static bool isArray_metallic_roughness_index(){ return false; }
        static const char* getFieldName_normal_index(){ return "normal_index";}
        static const char* getFieldTypeName_normal_index(){ return "int32_t";}
        static void set_normal_index(void* instance, void* field_value){ static_cast<TextureRefComponent*>(instance)->normal_index = *static_cast<int32_t*>(field_value);}
        static void* get_normal_index(void* instance){ return static_cast<void*>(&(static_cast<TextureRefComponent*>(instance)->normal_index));}
        static bool isArray_normal_index(){ return false; }
        static const char* getFieldName_occlusion_index(){ return "occlusion_index";}
        static const char* getFieldTypeName_occlusion_index(){ return "int32_t";}
        static void set_occlusion_index(void* instance, void* field_value){ static_cast<TextureRefComponent*>(instance)->occlusion_index = *static_cast<int32_t*>(field_value);}
        static void* get_occlusion_index(void* instance){ return static_cast<void*>(&(static_cast<TextureRefComponent*>(instance)->occlusion_index));}
        static bool isArray_occlusion_index(){ return false; }
        static const char* getFieldName_emissive_index(){ return "emissive_index";}
        static const char* getFieldTypeName_emissive_index(){ return "int32_t";}
        static void set_emissive_index(void* instance, void* field_value){ static_cast<TextureRefComponent*>(instance)->emissive_index = *static_cast<int32_t*>(field_value);}
        static void* get_emissive_index(void* instance){ return static_cast<void*>(&(static_cast<TextureRefComponent*>(instance)->emissive_index));}
        static bool isArray_emissive_index(){ return false; }

        // methods
        
    };
}//namespace TypeFieldReflectionOparator


    void TypeWrapperRegister_TextureRefComponent(){
        FieldFunctionTuple* field_function_tuple_base_color_index=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeTextureRefComponentOperator::set_base_color_index,
            &TypeFieldReflectionOparator::TypeTextureRefComponentOperator::get_base_color_index,
            &TypeFieldReflectionOparator::TypeTextureRefComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeTextureRefComponentOperator::getFieldName_base_color_index,
            &TypeFieldReflectionOparator::TypeTextureRefComponentOperator::getFieldTypeName_base_color_index,
            &TypeFieldReflectionOparator::TypeTextureRefComponentOperator::isArray_base_color_index);
        REGISTER_FIELD_TO_MAP("TextureRefComponent", field_function_tuple_base_color_index);
        FieldFunctionTuple* field_function_tuple_metallic_roughness_index=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeTextureRefComponentOperator::set_metallic_roughness_index,
            &TypeFieldReflectionOparator::TypeTextureRefComponentOperator::get_metallic_roughness_index,
            &TypeFieldReflectionOparator::TypeTextureRefComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeTextureRefComponentOperator::getFieldName_metallic_roughness_index,
            &TypeFieldReflectionOparator::TypeTextureRefComponentOperator::getFieldTypeName_metallic_roughness_index,
            &TypeFieldReflectionOparator::TypeTextureRefComponentOperator::isArray_metallic_roughness_index);
        REGISTER_FIELD_TO_MAP("TextureRefComponent", field_function_tuple_metallic_roughness_index);
        FieldFunctionTuple* field_function_tuple_normal_index=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeTextureRefComponentOperator::set_normal_index,
            &TypeFieldReflectionOparator::TypeTextureRefComponentOperator::get_normal_index,
            &TypeFieldReflectionOparator::TypeTextureRefComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeTextureRefComponentOperator::getFieldName_normal_index,
            &TypeFieldReflectionOparator::TypeTextureRefComponentOperator::getFieldTypeName_normal_index,
            &TypeFieldReflectionOparator::TypeTextureRefComponentOperator::isArray_normal_index);
        REGISTER_FIELD_TO_MAP("TextureRefComponent", field_function_tuple_normal_index);
        FieldFunctionTuple* field_function_tuple_occlusion_index=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeTextureRefComponentOperator::set_occlusion_index,
            &TypeFieldReflectionOparator::TypeTextureRefComponentOperator::get_occlusion_index,
            &TypeFieldReflectionOparator::TypeTextureRefComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeTextureRefComponentOperator::getFieldName_occlusion_index,
            &TypeFieldReflectionOparator::TypeTextureRefComponentOperator::getFieldTypeName_occlusion_index,
            &TypeFieldReflectionOparator::TypeTextureRefComponentOperator::isArray_occlusion_index);
        REGISTER_FIELD_TO_MAP("TextureRefComponent", field_function_tuple_occlusion_index);
        FieldFunctionTuple* field_function_tuple_emissive_index=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeTextureRefComponentOperator::set_emissive_index,
            &TypeFieldReflectionOparator::TypeTextureRefComponentOperator::get_emissive_index,
            &TypeFieldReflectionOparator::TypeTextureRefComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeTextureRefComponentOperator::getFieldName_emissive_index,
            &TypeFieldReflectionOparator::TypeTextureRefComponentOperator::getFieldTypeName_emissive_index,
            &TypeFieldReflectionOparator::TypeTextureRefComponentOperator::isArray_emissive_index);
        REGISTER_FIELD_TO_MAP("TextureRefComponent", field_function_tuple_emissive_index);

        
        
        
        ClassFunctionTuple* class_function_tuple_TextureRefComponent=new ClassFunctionTuple(
            &TypeFieldReflectionOparator::TypeTextureRefComponentOperator::getTextureRefComponentBaseClassReflectionInstanceList,
            &TypeFieldReflectionOparator::TypeTextureRefComponentOperator::constructorWithJson,
            &TypeFieldReflectionOparator::TypeTextureRefComponentOperator::writeByName);
        REGISTER_BASE_CLASS_TO_MAP("TextureRefComponent", class_function_tuple_TextureRefComponent);
    }
namespace TypeWrappersRegister{
    void TextureRefComponent()
    {
        TypeWrapperRegister_TextureRefComponent();
    }
}//namespace TypeWrappersRegister

}//namespace Reflection
}//namespace Coconut

