#include <string>

#include "cata_catch.h"
#include "color.h"
#include "item.h"
#include "itype.h"
#include "quantity_formatter.h"
#include "type_id.h"

static const itype_id itype_battery( "battery" );
static const itype_id itype_char_smoker( "char_smoker" );
static const itype_id itype_charcoal( "charcoal" );
static const itype_id itype_flashlight( "flashlight" );
static const itype_id itype_flour( "flour" );
static const itype_id itype_hammer( "hammer" );
static const itype_id itype_nail( "nail" );
static const itype_id itype_pseudo_app_oxygen_concentrator( "pseudo_app_oxygen_concentrator" );
static const itype_id itype_water_clean( "water_clean" );

static std::string measure( const itype_id &material, int count )
{
    return item( material ).type->item_measure_prefix( count );
}

static std::string name_of( const itype_id &material )
{
    return item( material ).type->nname( 1 );
}

TEST_CASE( "quantity_formatter_bracketed_quantity", "[quantity][quantity_formatter]" )
{
    const std::string colored = " " + colorize( "[x3]", c_light_gray );

    CHECK( quantity_formatter::bracketed_quantity( "x3", false ) == " [x3]" );
    CHECK( quantity_formatter::bracketed_quantity( "x3", true ) == colored );
}

TEST_CASE( "quantity_formatter_quantity_text", "[quantity][quantity_formatter]" )
{
    const item hammer( itype_hammer );
    const item charcoal( itype_charcoal );
    const item water( itype_water_clean );
    const std::string charcoal_weight = measure( itype_charcoal, 200 );
    const std::string water_volume = measure( itype_water_clean, 2 );

    CHECK( quantity_formatter::quantity_text( hammer, 3 ) == "x3" );
    CHECK( quantity_formatter::quantity_text( charcoal, 200 ) == charcoal_weight );
    CHECK( quantity_formatter::quantity_text( water, 2 ) == water_volume );
}

TEST_CASE( "quantity_formatter_name_with_quantity", "[quantity][quantity_formatter]" )
{
    const item hammer( itype_hammer );
    const item flour( itype_flour );
    const std::string hammer_name = hammer.tname( 1 );
    const std::string flour_name = flour.tname( 1 );
    const std::string one_hammer = hammer_name + " [x1]";
    const std::string three_hammers = hammer_name + " [x3]";
    const std::string one_flour = flour_name + " [" + measure( itype_flour, 1 ) + "]";
    const std::string five_flour = flour_name + " [" + measure( itype_flour, 5 ) + "]";

    CHECK( quantity_formatter::name_with_quantity( hammer, 1 ) == hammer_name );
    CHECK( quantity_formatter::name_with_quantity( hammer, 1, true ) == one_hammer );
    CHECK( quantity_formatter::name_with_quantity( hammer, 3 ) == three_hammers );
    CHECK( quantity_formatter::name_with_quantity( flour, 1 ) == one_flour );
    CHECK( quantity_formatter::name_with_quantity( flour, 5 ) == five_flour );
}

TEST_CASE( "quantity_formatter_charge_material", "[quantity][quantity_formatter]" )
{
    CHECK( quantity_formatter::charge_material( itype_char_smoker ) == itype_charcoal );
    CHECK( quantity_formatter::charge_material( itype_flashlight ) == itype_battery );
    CHECK( quantity_formatter::charge_material( itype_water_clean ) == itype_water_clean );
    CHECK( quantity_formatter::charge_material( itype_nail ) == itype_nail );
    CHECK( quantity_formatter::charge_material( itype_hammer ).is_null() );
    CHECK( quantity_formatter::charge_material( itype_pseudo_app_oxygen_concentrator ) ==
           itype_battery );
}

TEST_CASE( "quantity_formatter_ammo_amount_text", "[quantity][quantity_formatter]" )
{
    const std::string charcoal = measure( itype_charcoal, 6 ) + " " + name_of( itype_charcoal );
    const std::string nails = "x6 " + name_of( itype_nail );

    CHECK( quantity_formatter::ammo_amount_text( itype_charcoal, 6 ) == charcoal );
    CHECK( quantity_formatter::ammo_amount_text( itype_nail, 6 ) == nails );
    CHECK( quantity_formatter::ammo_amount_text( itype_battery, 6 ) == "6 kJ" );
    CHECK( quantity_formatter::ammo_amount_text( itype_id::NULL_ID(), 6 ) == "x6" );
}

TEST_CASE( "quantity_formatter_tool_charges_text", "[quantity][quantity_formatter]" )
{
    const std::string charcoal = measure( itype_charcoal, 6 ) + " " + name_of( itype_charcoal );
    const std::string nails = "x6 " + name_of( itype_nail );

    CHECK( quantity_formatter::tool_charges_text( itype_char_smoker, 6 ) == charcoal );
    CHECK( quantity_formatter::tool_charges_text( itype_flashlight, 6 ) == "6 kJ" );
    CHECK( quantity_formatter::tool_charges_text( itype_nail, 6 ) == nails );
    CHECK( quantity_formatter::tool_charges_text( itype_hammer, 6 ) == "x6" );
}

TEST_CASE( "quantity_formatter_current_max_text", "[quantity][quantity_formatter]" )
{
    const std::string current = measure( itype_charcoal, 150 );
    const std::string maximum = measure( itype_charcoal, 2000 );
    const std::string pair = current + "/" + maximum;
    const std::string named_pair = pair + " " + name_of( itype_charcoal );

    CHECK( quantity_formatter::current_max_text( 15, 17, itype_id::NULL_ID(), true ) == "15/17" );
    CHECK( quantity_formatter::current_max_text( 15, 17, itype_nail, true ) == "15/17" );
    CHECK( quantity_formatter::current_max_text( 0, 0, itype_id::NULL_ID(), false ) == "0/0" );
    CHECK( quantity_formatter::current_max_text( 150, 2000, itype_charcoal, false ) == pair );
    CHECK( quantity_formatter::current_max_text( 150, 2000, itype_charcoal, true ) == named_pair );
    CHECK( quantity_formatter::current_max_text( 5, 10, itype_battery, true ) == "5/10 kJ" );
}

TEST_CASE( "quantity_formatter_portion_text", "[quantity][quantity_formatter]" )
{
    const std::string used = measure( itype_charcoal, 6 );
    const std::string held = measure( itype_charcoal, 200 );
    const std::string part = used + " of " + held;
    const std::string named_part = part + " " + name_of( itype_charcoal );
    const std::string nails = "2 of 5 " + name_of( itype_nail );

    CHECK( quantity_formatter::portion_text( 2, 5, itype_id::NULL_ID(), true ) == "2 of 5" );
    CHECK( quantity_formatter::portion_text( 2, 5, itype_hammer, false ) == "2 of 5" );
    CHECK( quantity_formatter::portion_text( 2, 5, itype_nail, true ) == nails );
    CHECK( quantity_formatter::portion_text( 6, 200, itype_charcoal, false ) == part );
    CHECK( quantity_formatter::portion_text( 6, 200, itype_charcoal, true ) == named_part );
    CHECK( quantity_formatter::portion_text( 6, 50, itype_battery, true ) == "6 of 50 kJ" );
}

TEST_CASE( "quantity_formatter_count_with_amount", "[quantity][quantity_formatter]" )
{
    const std::string charcoal = "200 [" + measure( itype_charcoal, 200 ) + "]";

    CHECK( quantity_formatter::count_with_amount( 200, itype_charcoal ) == charcoal );
    CHECK( quantity_formatter::count_with_amount( 200, itype_nail ) == "200" );
}
