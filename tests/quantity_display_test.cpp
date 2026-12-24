#include <algorithm>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "ammo.h"
#include "calendar.h"
#include "cata_catch.h"
#include "character.h"
#include "color.h"
#include "coordinates.h"
#include "crafting_gui_helpers.h"
#include "item.h"
#include "item_category.h"
#include "item_components.h"
#include "item_location.h"
#include "item_tname.h"
#include "itype.h"
#include "map_entity_stack.h"
#include "map_helpers.h"
#include "options_helpers.h"
#include "output.h"
#include "player_helpers.h"
#include "pocket_type.h"
#include "quantity_formatter.h"
#include "recipe.h"
#include "requirements.h"
#include "ret_val.h"
#include "type_id.h"
#include "value_ptr.h"

static const itype_id itype_9mm( "9mm" );
static const itype_id itype_arrow_wood( "arrow_wood" );
static const itype_id itype_backpack( "backpack" );
static const itype_id itype_battery( "battery" );
static const itype_id itype_butter_test( "butter_test" );
static const itype_id itype_char_smoker( "char_smoker" );
static const itype_id itype_charcoal( "charcoal" );
static const itype_id itype_flashlight( "flashlight" );
static const itype_id itype_glock_19( "glock_19" );
static const itype_id itype_glockmag( "glockmag" );
static const itype_id itype_hammer( "hammer" );
static const itype_id itype_heavy_battery_cell( "heavy_battery_cell" );
static const itype_id itype_longbow( "longbow" );
static const itype_id itype_nail( "nail" );
static const itype_id itype_novel_romance( "novel_romance" );
static const itype_id itype_screwdriver( "screwdriver" );
static const itype_id itype_stick( "stick" );
static const itype_id itype_test_arrow_wood( "test_arrow_wood" );
static const itype_id itype_test_multimag_gun_consume( "test_multimag_gun_consume" );
static const itype_id itype_water_clean( "water_clean" );

static const recipe_id recipe_backpack( "backpack" );
static const recipe_id recipe_brazier( "brazier" );
static const recipe_id recipe_lamp_oil( "lamp_oil" );

static std::string plain_name( const item &it, unsigned int quantity = 0 )
{
    return remove_color_tags( it.display_name( quantity ) );
}

static std::string amount_of( const itype_id &material, int count )
{
    return quantity_formatter::quantity_text( item( material ), count );
}

TEST_CASE( "quantity_tool_requirement", "[requirements][quantity]" )
{
    const auto text = []( const itype_id & tool, int count, int batch ) {
        return tool_comp( tool, count ).to_string( batch );
    };
    const std::string smoker = item::nname( itype_char_smoker );

    CHECK( text( itype_char_smoker, 6, 1 ) ==
           smoker + " [" + quantity_formatter::tool_charges_text( itype_char_smoker, 6 ) + "]" );
    CHECK( text( itype_char_smoker, 6, 3 ) ==
           smoker + " [" + quantity_formatter::tool_charges_text( itype_char_smoker, 18 ) + "]" );
    CHECK( text( itype_flashlight, 6, 1 ) == item::nname( itype_flashlight ) + " [6 kJ]" );
    CHECK( text( itype_nail, 6, 1 ) == item::nname( itype_nail ) + " [x6]" );
    CHECK( text( itype_water_clean, 2, 1 ) ==
           item::nname( itype_water_clean ) + " [" + amount_of( itype_water_clean, 2 ) + "]" );
    CHECK( text( itype_hammer, -1, 1 ) == item::nname( itype_hammer ) );
}

TEST_CASE( "quantity_component_requirement", "[requirements][quantity]" )
{
    const std::string hammer = item( itype_hammer ).tname( 1, tname::base_item_name );

    CHECK( item_comp( itype_hammer, 1 ).to_string( 1, -1 ) == hammer + " [x1]" );
    CHECK( item_comp( itype_hammer, 4 ).to_string( 1, -1 ) == hammer + " [x4]" );
    CHECK( item_comp( itype_hammer, 4 ).to_string( 1, 2 ) == hammer + " [2/4]" );
}

TEST_CASE( "quantity_tool_names", "[item][display_name][quantity]" )
{
    override_option ammo_names( "AMMO_IN_NAMES", "false" );
    item smoker( itype_char_smoker );
    smoker.ammo_set( itype_charcoal, 150 );

    const std::string level =
        quantity_formatter::current_max_text( 150, 2000, itype_charcoal, true );
    CHECK_THAT( plain_name( smoker ), Catch::EndsWith( " [" + level + "]" ) );
}

TEST_CASE( "quantity_bow_names", "[item][display_name][quantity]" )
{
    override_option ammo_names( "AMMO_IN_NAMES", "true" );
    item bow( itype_longbow );

    CHECK_THAT( plain_name( bow ),
                Catch::EndsWith( " (" + ( *bow.ammo_types().begin() )->name() + ")" ) );

    REQUIRE( bow.put_in( item( itype_arrow_wood, calendar::turn_zero, 1 ),
                         pocket_type::MAGAZINE ).success() );
    CHECK_THAT( plain_name( bow ),
                Catch::EndsWith( " [1/1 " + item::nname( itype_arrow_wood ) + "]" ) );
}

TEST_CASE( "quantity_unfinished_craft_batch", "[item][tname][quantity]" )
{
    const recipe &rec = recipe_backpack.obj();
    const auto craft_name = [&rec]( int batch ) {
        return remove_color_tags( item( &rec, batch, {}, {} ).tname() );
    };
    const auto disassembly_name = [&rec]( int batch ) {
        item component( itype_stick );
        return remove_color_tags( item( &rec, batch, component ).tname() );
    };

    CHECK_THAT( craft_name( 3 ), Catch::Contains( rec.result_name() + " [x3] (" ) );
    CHECK( craft_name( 1 ).find( '[' ) == std::string::npos );
    CHECK_THAT( disassembly_name( 3 ), Catch::Contains( rec.result_name() + " [x3] (" ) );
    CHECK( disassembly_name( 1 ).find( '[' ) == std::string::npos );
    CHECK( disassembly_name( 0 ).find( '[' ) == std::string::npos );
}

TEST_CASE( "quantity_recipe_byproducts", "[crafting][gui][quantity]" )
{
    clear_avatar();
    clear_map();
    Character &you = get_player_character();
    const std::vector<Character *> group = { &you };

    const std::vector<recipe_id> recipes = { recipe_backpack, recipe_brazier, recipe_lamp_oil };
    for( const recipe_id &id : recipes ) {
        CAPTURE( id.str() );
        const recipe &rec = id.obj();
        REQUIRE( rec.has_byproducts() );
        for( int batch = 1; batch <= 2; ++batch ) {
            CAPTURE( batch );
            const availability avail( you, &rec, batch );
            const std::vector<std::string> lines =
                recipe_info( rec, avail, you, "", batch, 200, c_white, group );
            for( const auto &[byproduct, count] : rec.get_byproducts() ) {
                const std::string expected = "> " + quantity_formatter::name_with_quantity(
                                                 item( byproduct ), count * batch, true );
                CAPTURE( expected );
                const auto matches = [&expected]( const std::string_view line ) {
                    return remove_color_tags( line ) == remove_color_tags( expected );
                };
                CHECK( std::any_of( lines.begin(), lines.end(), matches ) );
            }
        }
    }
}

TEST_CASE( "quantity_consumption_requirements", "[item][quantity]" )
{
    const item smoker( itype_char_smoker );
    const int per_use = smoker.ammo_required();
    REQUIRE( per_use > 0 );
    CHECK( smoker.format_consumption_requirements() ==
           amount_of( itype_charcoal, per_use ) + " " + item::nname( itype_charcoal ) );

    const item gun( itype_glock_19 );
    REQUIRE( gun.ammo_required() == 1 );
    CHECK( gun.format_consumption_requirements() ==
           "x1 " + item::nname( gun.ammo_default() ) );
}

TEST_CASE( "quantity_partial_selection", "[item][display_name][quantity]" )
{
    const item hammer( itype_hammer );
    const std::string portion = quantity_formatter::portion_text( 2, 5, itype_hammer, false );
    CHECK( remove_color_tags( hammer.display_name_with_quantity( portion ) ) ==
           plain_name( hammer ) + " [2 of 5]" );
}

TEST_CASE( "quantity_book_chapters", "[item][display_name][quantity]" )
{
    clear_avatar();
    item book( itype_novel_romance );
    const int chapters = book.get_chapters();
    REQUIRE( chapters > 1 );

    CHECK_THAT( plain_name( book ),
                Catch::EndsWith( " [" + std::to_string( chapters ) + " chapters]" ) );
    while( book.get_remaining_chapters( get_player_character() ) > 1 ) {
        book.mark_chapter_as_read( get_player_character() );
    }
    CHECK_THAT( plain_name( book ), Catch::EndsWith( " [1 chapter]" ) );
    book.mark_chapter_as_read( get_player_character() );
    CHECK( plain_name( book ).find( '[' ) == std::string::npos );
}

TEST_CASE( "quantity_container_contents", "[item][tname][quantity][contents]" )
{
    item backpack( itype_backpack );
    const std::string bare = remove_color_tags( backpack.tname() );
    const auto insert = [&backpack]( const itype_id & what ) {
        REQUIRE( backpack.put_in( item( what ), pocket_type::CONTAINER ).success() );
    };
    const auto shown = [&backpack]() {
        return remove_color_tags( backpack.tname() );
    };

    SECTION( "different items never keep one of their names" ) {
        insert( itype_hammer );
        insert( itype_hammer );
        insert( itype_butter_test );
        CHECK_THAT( shown(), Catch::EndsWith( "> items [x3]" ) );
    }

    SECTION( "different items of one category show the category" ) {
        insert( itype_hammer );
        insert( itype_screwdriver );
        insert( itype_screwdriver );
        const std::string category = item( itype_hammer ).get_category_shallow().name_noun( 1 );
        CHECK_THAT( shown(), Catch::EndsWith( "> " + category + " [x3]" ) );
    }

    SECTION( "a stack of ammo does not hide the other items" ) {
        REQUIRE( backpack.put_in( item( itype_test_arrow_wood, calendar::turn_zero, 10 ),
                                  pocket_type::CONTAINER ).success() );
        CHECK_THAT( shown(), Catch::EndsWith( " [x10]" ) );
        insert( itype_hammer );
        CHECK_THAT( shown(), Catch::EndsWith( "> items [x2]" ) );
    }

    SECTION( "stacked containers with a single item" ) {
        CHECK( plain_name( backpack, 2 ).find( "[x1]" ) == std::string::npos );
        insert( itype_hammer );
        CHECK( plain_name( backpack ).find( "[x1]" ) == std::string::npos );
        CHECK_THAT( plain_name( backpack, 2 ), Catch::EndsWith( " [x1] [x2]" ) );
    }
}

TEST_CASE( "quantity_components_of_an_item", "[item][quantity]" )
{
    item made( itype_backpack );
    item part( itype_hammer );
    made.components.add( part );
    CHECK( made.components_to_string() == item( itype_hammer ).tname( 1 ) + " [x1]" );
    made.components.add( part );
    made.components.add( part );
    CHECK( made.components_to_string() == item( itype_hammer ).tname( 1 ) + " [x3]" );
}

TEST_CASE( "quantity_sidebar_weapon_ammo", "[character][quantity]" )
{
    clear_avatar();
    Character &you = get_player_character();
    item gun( itype_glock_19 );

    REQUIRE( you.wield( gun ) );
    CHECK( remove_color_tags( you.weapname_ammo() ) == "[0/0]" );

    item magazine( you.get_wielded_item()->magazine_default() );
    magazine.ammo_set( magazine.ammo_default(), 4 );
    const int capacity = magazine.ammo_capacity( magazine.loaded_ammo().ammo_type() );
    REQUIRE( you.get_wielded_item()->put_in( magazine, pocket_type::MAGAZINE_WELL ).success() );
    CHECK( remove_color_tags( you.weapname_ammo() ) == "[4/" + std::to_string( capacity ) + "]" );
}

TEST_CASE( "quantity_sidebar_multimag_ammo", "[character][multimag][quantity]" )
{
    clear_avatar();
    Character &you = get_player_character();
    item gun( itype_test_multimag_gun_consume );
    item rounds( itype_glockmag );
    rounds.ammo_set( itype_9mm, 4 );
    item cell( itype_heavy_battery_cell );
    cell.ammo_set( itype_battery, 50 );
    const std::string rounds_text = "4/" + std::to_string( rounds.ammo_capacity(
                                        itype_9mm->ammo->type ) );
    const std::string cell_text = "50/" + std::to_string( cell.ammo_capacity(
                                      itype_battery->ammo->type ) );
    REQUIRE( gun.put_in( rounds, pocket_type::MAGAZINE_WELL ).success() );
    REQUIRE( gun.put_in( cell, pocket_type::MAGAZINE_WELL ).success() );

    REQUIRE( you.wield( gun ) );
    CHECK( remove_color_tags( you.weapname_ammo() ) == "[" + rounds_text + ", " + cell_text + "]" );
}

TEST_CASE( "quantity_nearby_item_list", "[item][surroundings][quantity]" )
{
    const item hammer( itype_hammer );

    map_entity_stack<item> stack( &hammer, tripoint_rel_ms::zero );
    stack.add_at_pos( &hammer, tripoint_rel_ms::zero );
    stack.add_at_pos( &hammer, tripoint_rel_ms::zero );

    SECTION( "one place" ) {
        CHECK_THAT( remove_color_tags( stack.get_selected_name() ), Catch::EndsWith( " [x3]" ) );
        CHECK( stack.get_selected_name().find( "total" ) == std::string::npos );
    }

    SECTION( "several places" ) {
        stack.add_at_pos( &hammer, tripoint_rel_ms::north );
        stack.add_at_pos( &hammer, tripoint_rel_ms::north );
        const std::string name = remove_color_tags( stack.get_selected_name() );
        CHECK_THAT( name, Catch::StartsWith( "[1/2] " ) );
        CHECK_THAT( name, Catch::EndsWith( " [x3] (x5 total)" ) );
    }
}
