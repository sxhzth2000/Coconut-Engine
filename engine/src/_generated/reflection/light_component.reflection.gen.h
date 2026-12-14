#pragma once
#include "runtime\resource\res_type\components\light_component.h"

namespace Coconut{
    class LightComponent;
    class AmbientLightComponent;
namespace Reflection{
namespace TypeFieldReflectionOparator{
    class TypeLightComponentOperator{
    public:
        static const char* getClassName(){ return "LightComponent";}
        static void* constructorWithJson(const Json& json_context){
            LightComponent* ret_instance= new LightComponent;
            Serializer::read(json_context, *ret_instance);
            return ret_instance;
        }
        static Json writeByName(void* instance){
            return Serializer::write(*(LightComponent*)instance);
        }
        // base class
        static int getLightComponentBaseClassReflectionInstanceList(ReflectionInstance* &out_list, void* instance){
            int count = 0;
            
            return count;
        }
        // fields
        static const char* getFieldName_type(){ return "type";}
        static const char* getFieldTypeName_type(){ return "Coconut::LightType";}
        static void set_type(void* instance, void* field_value){ static_cast<LightComponent*>(instance)->type = *static_cast<Coconut::LightType*>(field_value);}
        static void* get_type(void* instance){ return static_cast<void*>(&(static_cast<LightComponent*>(instance)->type));}
        static bool isArray_type(){ return false; }
        static const char* getFieldName_color(){ return "color";}
        static const char* getFieldTypeName_color(){ return "glm::vec3";}
        static void set_color(void* instance, void* field_value){ static_cast<LightComponent*>(instance)->color = *static_cast<glm::vec3*>(field_value);}
        static void* get_color(void* instance){ return static_cast<void*>(&(static_cast<LightComponent*>(instance)->color));}
        static bool isArray_color(){ return false; }
        static const char* getFieldName_intensity(){ return "intensity";}
        static const char* getFieldTypeName_intensity(){ return "float";}
        static void set_intensity(void* instance, void* field_value){ static_cast<LightComponent*>(instance)->intensity = *static_cast<float*>(field_value);}
        static void* get_intensity(void* instance){ return static_cast<void*>(&(static_cast<LightComponent*>(instance)->intensity));}
        static bool isArray_intensity(){ return false; }
        static const char* getFieldName_direction(){ return "direction";}
        static const char* getFieldTypeName_direction(){ return "glm::vec3";}
        static void set_direction(void* instance, void* field_value){ static_cast<LightComponent*>(instance)->direction = *static_cast<glm::vec3*>(field_value);}
        static void* get_direction(void* instance){ return static_cast<void*>(&(static_cast<LightComponent*>(instance)->direction));}
        static bool isArray_direction(){ return false; }
        static const char* getFieldName_position(){ return "position";}
        static const char* getFieldTypeName_position(){ return "glm::vec3";}
        static void set_position(void* instance, void* field_value){ static_cast<LightComponent*>(instance)->position = *static_cast<glm::vec3*>(field_value);}
        static void* get_position(void* instance){ return static_cast<void*>(&(static_cast<LightComponent*>(instance)->position));}
        static bool isArray_position(){ return false; }
        static const char* getFieldName_range(){ return "range";}
        static const char* getFieldTypeName_range(){ return "float";}
        static void set_range(void* instance, void* field_value){ static_cast<LightComponent*>(instance)->range = *static_cast<float*>(field_value);}
        static void* get_range(void* instance){ return static_cast<void*>(&(static_cast<LightComponent*>(instance)->range));}
        static bool isArray_range(){ return false; }
        static const char* getFieldName_enabled(){ return "enabled";}
        static const char* getFieldTypeName_enabled(){ return "bool";}
        static void set_enabled(void* instance, void* field_value){ static_cast<LightComponent*>(instance)->enabled = *static_cast<bool*>(field_value);}
        static void* get_enabled(void* instance){ return static_cast<void*>(&(static_cast<LightComponent*>(instance)->enabled));}
        static bool isArray_enabled(){ return false; }

        // methods
        
    };
}//namespace TypeFieldReflectionOparator


    void TypeWrapperRegister_LightComponent(){
        FieldFunctionTuple* field_function_tuple_type=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeLightComponentOperator::set_type,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::get_type,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::getFieldName_type,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::getFieldTypeName_type,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::isArray_type);
        REGISTER_FIELD_TO_MAP("LightComponent", field_function_tuple_type);
        FieldFunctionTuple* field_function_tuple_color=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeLightComponentOperator::set_color,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::get_color,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::getFieldName_color,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::getFieldTypeName_color,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::isArray_color);
        REGISTER_FIELD_TO_MAP("LightComponent", field_function_tuple_color);
        FieldFunctionTuple* field_function_tuple_intensity=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeLightComponentOperator::set_intensity,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::get_intensity,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::getFieldName_intensity,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::getFieldTypeName_intensity,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::isArray_intensity);
        REGISTER_FIELD_TO_MAP("LightComponent", field_function_tuple_intensity);
        FieldFunctionTuple* field_function_tuple_direction=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeLightComponentOperator::set_direction,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::get_direction,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::getFieldName_direction,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::getFieldTypeName_direction,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::isArray_direction);
        REGISTER_FIELD_TO_MAP("LightComponent", field_function_tuple_direction);
        FieldFunctionTuple* field_function_tuple_position=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeLightComponentOperator::set_position,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::get_position,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::getFieldName_position,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::getFieldTypeName_position,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::isArray_position);
        REGISTER_FIELD_TO_MAP("LightComponent", field_function_tuple_position);
        FieldFunctionTuple* field_function_tuple_range=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeLightComponentOperator::set_range,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::get_range,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::getFieldName_range,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::getFieldTypeName_range,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::isArray_range);
        REGISTER_FIELD_TO_MAP("LightComponent", field_function_tuple_range);
        FieldFunctionTuple* field_function_tuple_enabled=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeLightComponentOperator::set_enabled,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::get_enabled,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::getFieldName_enabled,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::getFieldTypeName_enabled,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::isArray_enabled);
        REGISTER_FIELD_TO_MAP("LightComponent", field_function_tuple_enabled);

        
        
        
        ClassFunctionTuple* class_function_tuple_LightComponent=new ClassFunctionTuple(
            &TypeFieldReflectionOparator::TypeLightComponentOperator::getLightComponentBaseClassReflectionInstanceList,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::constructorWithJson,
            &TypeFieldReflectionOparator::TypeLightComponentOperator::writeByName);
        REGISTER_BASE_CLASS_TO_MAP("LightComponent", class_function_tuple_LightComponent);
    }namespace TypeFieldReflectionOparator{
    class TypeAmbientLightComponentOperator{
    public:
        static const char* getClassName(){ return "AmbientLightComponent";}
        static void* constructorWithJson(const Json& json_context){
            AmbientLightComponent* ret_instance= new AmbientLightComponent;
            Serializer::read(json_context, *ret_instance);
            return ret_instance;
        }
        static Json writeByName(void* instance){
            return Serializer::write(*(AmbientLightComponent*)instance);
        }
        // base class
        static int getAmbientLightComponentBaseClassReflectionInstanceList(ReflectionInstance* &out_list, void* instance){
            int count = 0;
            
            return count;
        }
        // fields
        static const char* getFieldName_color(){ return "color";}
        static const char* getFieldTypeName_color(){ return "glm::vec3";}
        static void set_color(void* instance, void* field_value){ static_cast<AmbientLightComponent*>(instance)->color = *static_cast<glm::vec3*>(field_value);}
        static void* get_color(void* instance){ return static_cast<void*>(&(static_cast<AmbientLightComponent*>(instance)->color));}
        static bool isArray_color(){ return false; }
        static const char* getFieldName_intensity(){ return "intensity";}
        static const char* getFieldTypeName_intensity(){ return "float";}
        static void set_intensity(void* instance, void* field_value){ static_cast<AmbientLightComponent*>(instance)->intensity = *static_cast<float*>(field_value);}
        static void* get_intensity(void* instance){ return static_cast<void*>(&(static_cast<AmbientLightComponent*>(instance)->intensity));}
        static bool isArray_intensity(){ return false; }

        // methods
        
    };
}//namespace TypeFieldReflectionOparator


    void TypeWrapperRegister_AmbientLightComponent(){
        FieldFunctionTuple* field_function_tuple_color=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeAmbientLightComponentOperator::set_color,
            &TypeFieldReflectionOparator::TypeAmbientLightComponentOperator::get_color,
            &TypeFieldReflectionOparator::TypeAmbientLightComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeAmbientLightComponentOperator::getFieldName_color,
            &TypeFieldReflectionOparator::TypeAmbientLightComponentOperator::getFieldTypeName_color,
            &TypeFieldReflectionOparator::TypeAmbientLightComponentOperator::isArray_color);
        REGISTER_FIELD_TO_MAP("AmbientLightComponent", field_function_tuple_color);
        FieldFunctionTuple* field_function_tuple_intensity=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeAmbientLightComponentOperator::set_intensity,
            &TypeFieldReflectionOparator::TypeAmbientLightComponentOperator::get_intensity,
            &TypeFieldReflectionOparator::TypeAmbientLightComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeAmbientLightComponentOperator::getFieldName_intensity,
            &TypeFieldReflectionOparator::TypeAmbientLightComponentOperator::getFieldTypeName_intensity,
            &TypeFieldReflectionOparator::TypeAmbientLightComponentOperator::isArray_intensity);
        REGISTER_FIELD_TO_MAP("AmbientLightComponent", field_function_tuple_intensity);

        
        
        
        ClassFunctionTuple* class_function_tuple_AmbientLightComponent=new ClassFunctionTuple(
            &TypeFieldReflectionOparator::TypeAmbientLightComponentOperator::getAmbientLightComponentBaseClassReflectionInstanceList,
            &TypeFieldReflectionOparator::TypeAmbientLightComponentOperator::constructorWithJson,
            &TypeFieldReflectionOparator::TypeAmbientLightComponentOperator::writeByName);
        REGISTER_BASE_CLASS_TO_MAP("AmbientLightComponent", class_function_tuple_AmbientLightComponent);
    }
namespace TypeWrappersRegister{
    void LightComponent()
    {
        TypeWrapperRegister_LightComponent();
    TypeWrapperRegister_AmbientLightComponent();
    }
}//namespace TypeWrappersRegister

}//namespace Reflection
}//namespace Coconut

