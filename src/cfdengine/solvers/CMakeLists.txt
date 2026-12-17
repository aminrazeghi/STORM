# Solvers as data: registry, blueprints, interpreter, layouts, families, fork adapters
add_subdirectory(catalog)
add_subdirectory(modules)
add_subdirectory(scope)

list(APPEND STORM_CORE_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/Blueprint.h
    ${CMAKE_CURRENT_SOURCE_DIR}/Blueprint.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/BlueprintInterpreter.h
    ${CMAKE_CURRENT_SOURCE_DIR}/BlueprintInterpreter.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/CaseLayouts.h
    ${CMAKE_CURRENT_SOURCE_DIR}/CaseLayouts.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Command.h
    ${CMAKE_CURRENT_SOURCE_DIR}/Condition.h
    ${CMAKE_CURRENT_SOURCE_DIR}/Condition.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/DictBuilder.h
    ${CMAKE_CURRENT_SOURCE_DIR}/DictBuilder.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/DictTemplate.h
    ${CMAKE_CURRENT_SOURCE_DIR}/DictTemplate.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/EffectiveCase.h
    ${CMAKE_CURRENT_SOURCE_DIR}/EffectiveCase.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/FieldWriter.h
    ${CMAKE_CURRENT_SOURCE_DIR}/FieldWriter.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/ForkAdapter.h
    ${CMAKE_CURRENT_SOURCE_DIR}/ForkAdapter.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/ICaseLayout.h
    ${CMAKE_CURRENT_SOURCE_DIR}/InitializationWriter.h
    ${CMAKE_CURRENT_SOURCE_DIR}/InitializationWriter.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/IPhysicsModule.h
    ${CMAKE_CURRENT_SOURCE_DIR}/ISolver.h
    ${CMAKE_CURRENT_SOURCE_DIR}/Issue.h
    ${CMAKE_CURRENT_SOURCE_DIR}/JsonSchema.h
    ${CMAKE_CURRENT_SOURCE_DIR}/JsonSchema.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/ModuleContext.h
    ${CMAKE_CURRENT_SOURCE_DIR}/ModuleContext.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/ModuleFactory.h
    ${CMAKE_CURRENT_SOURCE_DIR}/ModuleFactory.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/NumericsOverrides.h
    ${CMAKE_CURRENT_SOURCE_DIR}/NumericsOverrides.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/ParameterReferences.h
    ${CMAKE_CURRENT_SOURCE_DIR}/ParameterReferences.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Selector.h
    ${CMAKE_CURRENT_SOURCE_DIR}/Selector.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/SolverBase.h
    ${CMAKE_CURRENT_SOURCE_DIR}/SolverBase.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/SolverDefinition.h
    ${CMAKE_CURRENT_SOURCE_DIR}/SolverDefinition.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/SolverFamilies.h
    ${CMAKE_CURRENT_SOURCE_DIR}/SolverFamilies.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/SolverRegistry.h
    ${CMAKE_CURRENT_SOURCE_DIR}/SolverRegistry.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/StepPipeline.h
    ${CMAKE_CURRENT_SOURCE_DIR}/StepPipeline.cpp
)

# Bundled under :/storm/solvers, relative to STORM_SOLVER_DATA_BASE
list(APPEND STORM_SOLVER_DATA
    ${CMAKE_CURRENT_SOURCE_DIR}/solvers.json
    ${CMAKE_CURRENT_SOURCE_DIR}/solvers.schema.json
)

set(STORM_CORE_SOURCES ${STORM_CORE_SOURCES} PARENT_SCOPE)
set(STORM_SOLVER_DATA ${STORM_SOLVER_DATA} PARENT_SCOPE)
set(STORM_SOLVER_DATA_BASE ${CMAKE_CURRENT_SOURCE_DIR} PARENT_SCOPE)
