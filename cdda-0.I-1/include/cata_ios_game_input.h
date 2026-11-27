// Adapted from the pinned official CDDA Android state queries (CC BY-SA 3.0).
// No UIKit policy or filesystem writes belong in this adapter.
#pragma once
#include "action.h"
#include "avatar.h"
#include "character.h"
#include "flag.h"
#include "game_constants.h"
#include "game.h"
#include "inventory.h"
#include "item.h"
#include "item_location.h"
#include "map.h"
#include "vehicle.h"
#include "vpart_position.h"
#include "worldfactory.h"
#include <set>
#include <climits>
struct cata_ios_game_queries {
    std::set<action_id> recommended, obsolete;
};
inline cata_ios_game_queries cata_ios_query_actions() {
    const flag_id flag_REACH_ATTACK("REACH_ATTACK");
#if !defined(CZ_LEGACY)
    // Actions to add
    std::set<action_id> actions;

    // Actions to remove - we only want to remove things that we're 100% sure won't be useful to players otherwise
    std::set<action_id> actions_remove;

    Character &player_character = get_player_character();
    // Check if we're in a potential combat situation, if so, sort a few actions to the top.
    if( !player_character.get_hostile_creatures( MAX_VIEW_DISTANCE ).empty() ) {
        // Only prioritize movement options if we're not driving.
        if( !player_character.controlling_vehicle ) {
            actions.insert( ACTION_CYCLE_MOVE );
        }
        // Only prioritize fire weapon options if we're wielding a ranged weapon.
        item_location wielded = player_character.get_wielded_item();
        if( wielded ) {
            if( wielded->is_gun() || wielded->has_flag( flag_REACH_ATTACK ) ) {
                actions.insert( ACTION_FIRE );
            }
        }
    }

    // If we're already running, make it simple to toggle running to off.
    if( player_character.is_running() ) {
        actions.insert( ACTION_TOGGLE_RUN );
    }
    // If we're already crouching, make it simple to toggle crouching to off.
    if( player_character.is_crouching() ) {
        actions.insert( ACTION_TOGGLE_CROUCH );
    }
    // If we're already prone, make it simple to toggle prone to off.
    if( player_character.is_prone() ) {
        actions.insert( ACTION_TOGGLE_PRONE );
    }

    // We're not already running or in combat, so remove cycle walk/run
    if( std::find( actions.begin(), actions.end(), ACTION_CYCLE_MOVE ) == actions.end() ) {
        actions_remove.insert( ACTION_CYCLE_MOVE );
    }

    map &here = get_map();
    // Check if we can perform one of our actions on nearby terrain. If so,
    // display that action at the top of the list.
    for( int dx = -1; dx <= 1; dx++ ) {
        for( int dy = -1; dy <= 1; dy++ ) {
            int x = player_character.posx( here ) + dx;
            int y = player_character.posy( here ) + dy;
            int z = player_character.posz();
            const tripoint pos( x, y, z );
            const tripoint_bub_ms bub_pos( pos );
            // Check if we're near a vehicle, if so, vehicle controls should be top.
            {
                const optional_vpart_position vp = here.veh_at( bub_pos );
                if( vp ) {
                    if( const std::optional<vpart_reference> controlpart = vp.part_with_feature( "CONTROLS", true ) ) {
                        actions.insert( ACTION_CONTROL_VEHICLE );
                    }
                    const std::optional<vpart_reference> openablepart = vp.part_with_feature( "OPENABLE", true );
                    if( openablepart && openablepart->part().open && ( dx != 0 ||
                            dy != 0 ) ) { // an open door adjacent to us
                        actions.insert( ACTION_CLOSE );
                    }
                    const std::optional<vpart_reference> curtainpart = vp.part_with_feature( "CURTAIN", true );
                    if( curtainpart && curtainpart->part().open && ( dx != 0 || dy != 0 ) ) {
                        actions.insert( ACTION_CLOSE );
                    }
                    const std::optional<vpart_reference> cargopart = vp.cargo();
                    if( cargopart && ( !cargopart->items().empty() ) ) {
                        actions.insert( ACTION_PICKUP );
                    }
                }
            }

            if( dx != 0 || dy != 0 ) {
                // Check for actions that work on nearby tiles
                //if( can_interact_at( ACTION_OPEN, here, pos ) ) {
                // don't bother with open since user can just walk into target
                //}
                if( can_interact_at( ACTION_CLOSE, here, bub_pos ) ) {
                    actions.insert( ACTION_CLOSE );
                }
                if( can_interact_at( ACTION_EXAMINE, here, bub_pos ) ) {
                    actions.insert( ACTION_EXAMINE );
                }
            } else {
                // Check for actions that work on own tile only
                if( can_interact_at( ACTION_BUTCHER, here, bub_pos ) ) {
                    actions.insert( ACTION_BUTCHER );
                } else {
                    actions_remove.insert( ACTION_BUTCHER );
                }

                if( can_interact_at( ACTION_MOVE_UP, here, bub_pos ) ) {
                    actions.insert( ACTION_MOVE_UP );
                } else {
                    actions_remove.insert( ACTION_MOVE_UP );
                }

                if( can_interact_at( ACTION_MOVE_DOWN, here, bub_pos ) ) {
                    actions.insert( ACTION_MOVE_DOWN );
                } else {
                    actions_remove.insert( ACTION_MOVE_DOWN );
                }
            }

            // Check for actions that work on nearby tiles and own tile
            if( can_interact_at( ACTION_PICKUP, here, bub_pos ) ) {
                actions.insert( ACTION_PICKUP );
            }
        }
    }

    // We're not near a vehicle, so remove control vehicle
    if( std::find( actions.begin(), actions.end(), ACTION_CONTROL_VEHICLE ) == actions.end() ) {
        actions_remove.insert( ACTION_CONTROL_VEHICLE );
    }

    // We're not able to close anything nearby, so remove it
    if( std::find( actions.begin(), actions.end(), ACTION_CLOSE ) == actions.end() ) {
        actions_remove.insert( ACTION_CLOSE );
    }

    // We're not able to examine anything nearby, so remove it
    if( std::find( actions.begin(), actions.end(), ACTION_EXAMINE ) == actions.end() ) {
        actions_remove.insert( ACTION_EXAMINE );
    }

    // We're not able to pickup anything nearby, so remove it
    if( std::find( actions.begin(), actions.end(), ACTION_PICKUP ) == actions.end() ) {
        actions_remove.insert( ACTION_PICKUP );
    }

    // Check if we can't move because of safe mode - if so, add ability to ignore
    if( g && !g->check_safe_mode_allowed( false ) ) {
        actions.insert( ACTION_IGNORE_ENEMY );
        actions.insert( ACTION_TOGGLE_SAFEMODE );
    } else {
        actions_remove.insert( ACTION_IGNORE_ENEMY );
        actions_remove.insert( ACTION_TOGGLE_SAFEMODE );
    }

    // Check if we're significantly hungry or thirsty - if so, add eat
    if( player_character.get_hunger() > 100 || player_character.get_thirst() > 40 ) {
        actions.insert( ACTION_EAT );
    }

    // Check if we're dead tired - if so, add sleep
    if( player_character.get_sleepiness() > sleepiness_levels::DEAD_TIRED ) {
        actions.insert( ACTION_SLEEP );
    }

#elif !defined(CZ_ENGINE_0G)
    // Actions to add
    std::set<action_id> actions;

    // Actions to remove - we only want to remove things that we're 100% sure won't be useful to players otherwise
    std::set<action_id> actions_remove;

    Character &player_character = get_player_character();
    // Check if we're in a potential combat situation, if so, sort a few actions to the top.
    if( !player_character.get_hostile_creatures( 60 ).empty() ) {
        // Only prioritize movement options if we're not driving.
        if( !player_character.controlling_vehicle ) {
            actions.insert( ACTION_CYCLE_MOVE );
        }
        // Only prioritize fire weapon options if we're wielding a ranged weapon.
        item_location wielded = player_character.get_wielded_item();
        if( wielded ) {
            if( wielded->is_gun() || wielded->has_flag( flag_REACH_ATTACK ) ) {
                actions.insert( ACTION_FIRE );
            }
        }
    }

    // If we're already running, make it simple to toggle running to off.
    if( player_character.is_running() ) {
        actions.insert( ACTION_TOGGLE_RUN );
    }
    // If we're already crouching, make it simple to toggle crouching to off.
    if( player_character.is_crouching() ) {
        actions.insert( ACTION_TOGGLE_CROUCH );
    }
    // If we're already prone, make it simple to toggle prone to off.
    if( player_character.is_prone() ) {
        actions.insert( ACTION_TOGGLE_PRONE );
    }

    // We're not already running or in combat, so remove cycle walk/run
    if( std::find( actions.begin(), actions.end(), ACTION_CYCLE_MOVE ) == actions.end() ) {
        actions_remove.insert( ACTION_CYCLE_MOVE );
    }

    map &here = get_map();
    // Check if we can perform one of our actions on nearby terrain. If so,
    // display that action at the top of the list.
    for( int dx = -1; dx <= 1; dx++ ) {
        for( int dy = -1; dy <= 1; dy++ ) {
            int x = player_character.posx() + dx;
            int y = player_character.posy() + dy;
            int z = player_character.posz();
            const tripoint pos( x, y, z );

            // Check if we're near a vehicle, if so, vehicle controls should be top.
            {
                const optional_vpart_position vp = here.veh_at( pos );
                if( vp ) {
                    if( const std::optional<vpart_reference> controlpart = vp.part_with_feature( "CONTROLS", true ) ) {
                        actions.insert( ACTION_CONTROL_VEHICLE );
                    }
                    const std::optional<vpart_reference> openablepart = vp.part_with_feature( "OPENABLE", true );
                    if( openablepart && openablepart->part().open && ( dx != 0 ||
                            dy != 0 ) ) { // an open door adjacent to us
                        actions.insert( ACTION_CLOSE );
                    }
                    const std::optional<vpart_reference> curtainpart = vp.part_with_feature( "CURTAIN", true );
                    if( curtainpart && curtainpart->part().open && ( dx != 0 || dy != 0 ) ) {
                        actions.insert( ACTION_CLOSE );
                    }
                    const std::optional<vpart_reference> cargopart = vp.cargo();
                    if( cargopart && ( !cargopart->items().empty() ) ) {
                        actions.insert( ACTION_PICKUP );
                    }
                }
            }

            if( dx != 0 || dy != 0 ) {
                // Check for actions that work on nearby tiles
                //if( can_interact_at( ACTION_OPEN, pos ) ) {
                // don't bother with open since user can just walk into target
                //}
                if( can_interact_at( ACTION_CLOSE, pos ) ) {
                    actions.insert( ACTION_CLOSE );
                }
                if( can_interact_at( ACTION_EXAMINE, pos ) ) {
                    actions.insert( ACTION_EXAMINE );
                }
            } else {
                // Check for actions that work on own tile only
                if( can_interact_at( ACTION_BUTCHER, pos ) ) {
                    actions.insert( ACTION_BUTCHER );
                } else {
                    actions_remove.insert( ACTION_BUTCHER );
                }

                if( can_interact_at( ACTION_MOVE_UP, pos ) ) {
                    actions.insert( ACTION_MOVE_UP );
                } else {
                    actions_remove.insert( ACTION_MOVE_UP );
                }

                if( can_interact_at( ACTION_MOVE_DOWN, pos ) ) {
                    actions.insert( ACTION_MOVE_DOWN );
                } else {
                    actions_remove.insert( ACTION_MOVE_DOWN );
                }
            }

            // Check for actions that work on nearby tiles and own tile
            if( can_interact_at( ACTION_PICKUP, pos ) ) {
                actions.insert( ACTION_PICKUP );
            }
        }
    }

    // We're not near a vehicle, so remove control vehicle
    if( std::find( actions.begin(), actions.end(), ACTION_CONTROL_VEHICLE ) == actions.end() ) {
        actions_remove.insert( ACTION_CONTROL_VEHICLE );
    }

    // We're not able to close anything nearby, so remove it
    if( std::find( actions.begin(), actions.end(), ACTION_CLOSE ) == actions.end() ) {
        actions_remove.insert( ACTION_CLOSE );
    }

    // We're not able to examine anything nearby, so remove it
    if( std::find( actions.begin(), actions.end(), ACTION_EXAMINE ) == actions.end() ) {
        actions_remove.insert( ACTION_EXAMINE );
    }

    // We're not able to pickup anything nearby, so remove it
    if( std::find( actions.begin(), actions.end(), ACTION_PICKUP ) == actions.end() ) {
        actions_remove.insert( ACTION_PICKUP );
    }

    // Check if we can't move because of safe mode - if so, add ability to ignore
    if( g && !g->check_safe_mode_allowed( false ) ) {
        actions.insert( ACTION_IGNORE_ENEMY );
        actions.insert( ACTION_TOGGLE_SAFEMODE );
    } else {
        actions_remove.insert( ACTION_IGNORE_ENEMY );
        actions_remove.insert( ACTION_TOGGLE_SAFEMODE );
    }

    // Check if we're significantly hungry or thirsty - if so, add eat
    if( player_character.get_hunger() > 100 || player_character.get_thirst() > 40 ) {
        actions.insert( ACTION_EAT );
    }

    // Check if we're dead tired - if so, add sleep
    if( player_character.get_fatigue() > fatigue_levels::DEAD_TIRED ) {
        actions.insert( ACTION_SLEEP );
    }

#else
    // Actions to add
    std::set<action_id> actions;

    // Actions to remove - we only want to remove things that we're 100% sure won't be useful to players otherwise
    std::set<action_id> actions_remove;

    Character &player_character = get_player_character();
    // Check if we're in a potential combat situation, if so, sort a few actions to the top.
    if( !player_character.get_hostile_creatures( 60 ).empty() ) {
        // Only prioritize movement options if we're not driving.
        if( !player_character.controlling_vehicle ) {
            actions.insert( ACTION_CYCLE_MOVE );
        }
        // Only prioritize fire weapon options if we're wielding a ranged weapon.
        item_location wielded = player_character.get_wielded_item();
        if( wielded ) {
            if( wielded->is_gun() || wielded->has_flag( flag_REACH_ATTACK ) ) {
                actions.insert( ACTION_FIRE );
            }
        }
    }

    // If we're already running, make it simple to toggle running to off.
    if( player_character.is_running() ) {
        actions.insert( ACTION_TOGGLE_RUN );
    }
    // If we're already crouching, make it simple to toggle crouching to off.
    if( player_character.is_crouching() ) {
        actions.insert( ACTION_TOGGLE_CROUCH );
    }

    // We're not already running or in combat, so remove cycle walk/run
    if( std::find( actions.begin(), actions.end(), ACTION_CYCLE_MOVE ) == actions.end() ) {
        actions_remove.insert( ACTION_CYCLE_MOVE );
    }

    map &here = get_map();
    // Check if we can perform one of our actions on nearby terrain. If so,
    // display that action at the top of the list.
    for( int dx = -1; dx <= 1; dx++ ) {
        for( int dy = -1; dy <= 1; dy++ ) {
            int x = player_character.posx() + dx;
            int y = player_character.posy() + dy;
            int z = player_character.posz();
            const tripoint pos( x, y, z );

            // Check if we're near a vehicle, if so, vehicle controls should be top.
            {
                const optional_vpart_position vp = here.veh_at( pos );
                vehicle *const veh = veh_pointer_or_null( vp );
                if( veh ) {
                    const int veh_part = vp ? vp->part_index() : -1;
                    if( veh->part_with_feature( veh_part, "CONTROLS", true ) >= 0 ) {
                        actions.insert( ACTION_CONTROL_VEHICLE );
                    }
                    const int openablepart = veh->part_with_feature( veh_part, "OPENABLE", true );
                    if( openablepart >= 0 && veh->part( openablepart ).open && ( dx != 0 ||
                            dy != 0 ) ) { // an open door adjacent to us
                        actions.insert( ACTION_CLOSE );
                    }
                    const int curtainpart = veh->part_with_feature( veh_part, "CURTAIN", true );
                    if( curtainpart >= 0 && veh->part( curtainpart ).open && ( dx != 0 || dy != 0 ) ) {
                        actions.insert( ACTION_CLOSE );
                    }
                    const int cargopart = veh->part_with_feature( veh_part, "CARGO", true );
                    if( cargopart >= 0 && ( !veh->get_items( cargopart ).empty() ) ) {
                        actions.insert( ACTION_PICKUP );
                    }
                }
            }

            if( dx != 0 || dy != 0 ) {
                // Check for actions that work on nearby tiles
                //if( can_interact_at( ACTION_OPEN, pos ) ) {
                // don't bother with open since user can just walk into target
                //}
                if( can_interact_at( ACTION_CLOSE, pos ) ) {
                    actions.insert( ACTION_CLOSE );
                }
                if( can_interact_at( ACTION_EXAMINE, pos ) ) {
                    actions.insert( ACTION_EXAMINE );
                }
            } else {
                // Check for actions that work on own tile only
                if( can_interact_at( ACTION_BUTCHER, pos ) ) {
                    actions.insert( ACTION_BUTCHER );
                } else {
                    actions_remove.insert( ACTION_BUTCHER );
                }

                if( can_interact_at( ACTION_MOVE_UP, pos ) ) {
                    actions.insert( ACTION_MOVE_UP );
                } else {
                    actions_remove.insert( ACTION_MOVE_UP );
                }

                if( can_interact_at( ACTION_MOVE_DOWN, pos ) ) {
                    actions.insert( ACTION_MOVE_DOWN );
                } else {
                    actions_remove.insert( ACTION_MOVE_DOWN );
                }
            }

            // Check for actions that work on nearby tiles and own tile
            if( can_interact_at( ACTION_PICKUP, pos ) ) {
                actions.insert( ACTION_PICKUP );
            }
        }
    }

    // We're not near a vehicle, so remove control vehicle
    if( std::find( actions.begin(), actions.end(), ACTION_CONTROL_VEHICLE ) == actions.end() ) {
        actions_remove.insert( ACTION_CONTROL_VEHICLE );
    }

    // We're not able to close anything nearby, so remove it
    if( std::find( actions.begin(), actions.end(), ACTION_CLOSE ) == actions.end() ) {
        actions_remove.insert( ACTION_CLOSE );
    }

    // We're not able to examine anything nearby, so remove it
    if( std::find( actions.begin(), actions.end(), ACTION_EXAMINE ) == actions.end() ) {
        actions_remove.insert( ACTION_EXAMINE );
    }

    // We're not able to pickup anything nearby, so remove it
    if( std::find( actions.begin(), actions.end(), ACTION_PICKUP ) == actions.end() ) {
        actions_remove.insert( ACTION_PICKUP );
    }

    // Check if we can't move because of safe mode - if so, add ability to ignore
    if( g && !g->check_safe_mode_allowed( false ) ) {
        actions.insert( ACTION_IGNORE_ENEMY );
        actions.insert( ACTION_TOGGLE_SAFEMODE );
    } else {
        actions_remove.insert( ACTION_IGNORE_ENEMY );
        actions_remove.insert( ACTION_TOGGLE_SAFEMODE );
    }

    // Check if we're significantly hungry or thirsty - if so, add eat
    if( player_character.get_hunger() > 100 || player_character.get_thirst() > 40 ) {
        actions.insert( ACTION_EAT );
    }

    // Check if we're dead tired - if so, add sleep
    if( player_character.get_fatigue() > fatigue_levels::DEAD_TIRED ) {
        actions.insert( ACTION_SLEEP );
    }

#endif
    return {std::move(actions), std::move(actions_remove)};
}
