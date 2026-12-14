#pragma once
#include "runtime\core\meta\reflection_example\player.h"

namespace Coconut{
    class Player;
namespace Reflection{
namespace TypeFieldReflectionOparator{
    class TypePlayerOperator{
    public:
        static const char* getClassName(){ return "Player";}
        static void* constructorWithJson(const Json& json_context){
            Player* ret_instance= new Player;
            Serializer::read(json_context, *ret_instance);
            return ret_instance;
        }
        static Json writeByName(void* instance){
            return Serializer::write(*(Player*)instance);
        }
        // base class
        static int getPlayerBaseClassReflectionInstanceList(ReflectionInstance* &out_list, void* instance){
            int count = 0;
            
            return count;
        }
        // fields
        static const char* getFieldName_name(){ return "name";}
        static const char* getFieldTypeName_name(){ return "std::string";}
        static void set_name(void* instance, void* field_value){ static_cast<Player*>(instance)->name = *static_cast<std::string*>(field_value);}
        static void* get_name(void* instance){ return static_cast<void*>(&(static_cast<Player*>(instance)->name));}
        static bool isArray_name(){ return false; }
        static const char* getFieldName_level(){ return "level";}
        static const char* getFieldTypeName_level(){ return "int";}
        static void set_level(void* instance, void* field_value){ static_cast<Player*>(instance)->level = *static_cast<int*>(field_value);}
        static void* get_level(void* instance){ return static_cast<void*>(&(static_cast<Player*>(instance)->level));}
        static bool isArray_level(){ return false; }
        static const char* getFieldName_health(){ return "health";}
        static const char* getFieldTypeName_health(){ return "float";}
        static void set_health(void* instance, void* field_value){ static_cast<Player*>(instance)->health = *static_cast<float*>(field_value);}
        static void* get_health(void* instance){ return static_cast<void*>(&(static_cast<Player*>(instance)->health));}
        static bool isArray_health(){ return false; }
        static const char* getFieldName_scores(){ return "scores";}
        static const char* getFieldTypeName_scores(){ return "std::vector<int>";}
        static void set_scores(void* instance, void* field_value){ static_cast<Player*>(instance)->scores = *static_cast<std::vector<int>*>(field_value);}
        static void* get_scores(void* instance){ return static_cast<void*>(&(static_cast<Player*>(instance)->scores));}
        static bool isArray_scores(){ return true; }

        // methods
        
    };
}//namespace TypeFieldReflectionOparator
namespace ArrayReflectionOperator{
#ifndef ArraystdSSvectorLintROperatorMACRO
#define ArraystdSSvectorLintROperatorMACRO
    class ArraystdSSvectorLintROperator{
        public:
            static const char* getArrayTypeName(){ return "std::vector<int>";}
            static const char* getElementTypeName(){ return "int";}
            static int getSize(void* instance){
                //todo: should check validation
                return static_cast<int>(static_cast<std::vector<int>*>(instance)->size());
            }
            static void* get(int index,void* instance){
                //todo: should check validation
                return static_cast<void*>(&((*static_cast<std::vector<int>*>(instance))[index]));
            }
            static void set(int index, void* instance, void* element_value){
                //todo: should check validation
                (*static_cast<std::vector<int>*>(instance))[index] = *static_cast<int*>(element_value);
            }
    };
#endif //ArraystdSSvectorLintROperator
}//namespace ArrayReflectionOperator

    void TypeWrapperRegister_Player(){
        FieldFunctionTuple* field_function_tuple_name=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypePlayerOperator::set_name,
            &TypeFieldReflectionOparator::TypePlayerOperator::get_name,
            &TypeFieldReflectionOparator::TypePlayerOperator::getClassName,
            &TypeFieldReflectionOparator::TypePlayerOperator::getFieldName_name,
            &TypeFieldReflectionOparator::TypePlayerOperator::getFieldTypeName_name,
            &TypeFieldReflectionOparator::TypePlayerOperator::isArray_name);
        REGISTER_FIELD_TO_MAP("Player", field_function_tuple_name);
        FieldFunctionTuple* field_function_tuple_level=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypePlayerOperator::set_level,
            &TypeFieldReflectionOparator::TypePlayerOperator::get_level,
            &TypeFieldReflectionOparator::TypePlayerOperator::getClassName,
            &TypeFieldReflectionOparator::TypePlayerOperator::getFieldName_level,
            &TypeFieldReflectionOparator::TypePlayerOperator::getFieldTypeName_level,
            &TypeFieldReflectionOparator::TypePlayerOperator::isArray_level);
        REGISTER_FIELD_TO_MAP("Player", field_function_tuple_level);
        FieldFunctionTuple* field_function_tuple_health=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypePlayerOperator::set_health,
            &TypeFieldReflectionOparator::TypePlayerOperator::get_health,
            &TypeFieldReflectionOparator::TypePlayerOperator::getClassName,
            &TypeFieldReflectionOparator::TypePlayerOperator::getFieldName_health,
            &TypeFieldReflectionOparator::TypePlayerOperator::getFieldTypeName_health,
            &TypeFieldReflectionOparator::TypePlayerOperator::isArray_health);
        REGISTER_FIELD_TO_MAP("Player", field_function_tuple_health);
        FieldFunctionTuple* field_function_tuple_scores=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypePlayerOperator::set_scores,
            &TypeFieldReflectionOparator::TypePlayerOperator::get_scores,
            &TypeFieldReflectionOparator::TypePlayerOperator::getClassName,
            &TypeFieldReflectionOparator::TypePlayerOperator::getFieldName_scores,
            &TypeFieldReflectionOparator::TypePlayerOperator::getFieldTypeName_scores,
            &TypeFieldReflectionOparator::TypePlayerOperator::isArray_scores);
        REGISTER_FIELD_TO_MAP("Player", field_function_tuple_scores);

        
        
        ArrayFunctionTuple* array_tuple_stdSSvectorLintR = new  ArrayFunctionTuple(
            &ArrayReflectionOperator::ArraystdSSvectorLintROperator::set,
            &ArrayReflectionOperator::ArraystdSSvectorLintROperator::get,
            &ArrayReflectionOperator::ArraystdSSvectorLintROperator::getSize,
            &ArrayReflectionOperator::ArraystdSSvectorLintROperator::getArrayTypeName,
            &ArrayReflectionOperator::ArraystdSSvectorLintROperator::getElementTypeName);
        REGISTER_ARRAY_TO_MAP("std::vector<int>", array_tuple_stdSSvectorLintR);
        ClassFunctionTuple* class_function_tuple_Player=new ClassFunctionTuple(
            &TypeFieldReflectionOparator::TypePlayerOperator::getPlayerBaseClassReflectionInstanceList,
            &TypeFieldReflectionOparator::TypePlayerOperator::constructorWithJson,
            &TypeFieldReflectionOparator::TypePlayerOperator::writeByName);
        REGISTER_BASE_CLASS_TO_MAP("Player", class_function_tuple_Player);
    }
namespace TypeWrappersRegister{
    void Player()
    {
        TypeWrapperRegister_Player();
    }
}//namespace TypeWrappersRegister

}//namespace Reflection
}//namespace Coconut

