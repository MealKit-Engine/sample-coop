# Reference sample of the engine repo: co-op third person (project folder = samples/coop: mealkit.project, assets/, art/).
#   Game build:   coop.exe (mp_test.ps1 -Exe build\windows\Release\bin\coop.exe)
#   Editor build: coop_game.dll (loaded by MkEditor)
# Not a template (yet): it checks the stage 4 gameplay features as the core of a game (terrain, chasers on the navigation mesh,
# active ragdolls, virtual cameras and the intro cutscene, the animation state table).
#   sim/  deterministic simulation (SimCheck checks the rules at build time)
#   view/ camera, local input, drawing
#   app/  main (shipping exe), GameSession (runs one match), GameModule (editor entry point)
mealkit_add_game(coop SOURCE_DIR .)
# View scripts (assets/scripts/*.wasm of the game and of mods) when the engine build has the opt-in script module (modules/script)
if(TARGET mealkit_script)
    foreach(game_target coop coop_game)
        if(TARGET ${game_target})
            target_link_libraries(${game_target} PRIVATE mealkit_script)
            target_compile_definitions(${game_target} PRIVATE COOP_HAS_SCRIPT=1)
        endif()
    endforeach()
endif()
# Voice chat when the engine build has the opt-in voice module (modules/voice): push-to-talk, a speaking dot on the name tag
if(TARGET mealkit_voice)
    foreach(game_target coop coop_game)
        if(TARGET ${game_target})
            target_link_libraries(${game_target} PRIVATE mealkit_voice)
            target_compile_definitions(${game_target} PRIVATE COOP_HAS_VOICE=1)
        endif()
    endforeach()
endif()
