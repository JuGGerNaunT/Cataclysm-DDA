#include "quantity_formatter.h"

#include <memory>
#include <set>

#include "ammo.h"
#include "color.h"
#include "flag.h"
#include "item.h"
#include "itype.h"
#include "string_formatter.h"
#include "translations.h"
#include "units_utility.h"
#include "value_ptr.h"

static const ammotype ammo_battery( "battery" );

static const itype_id itype_battery( "battery" );

std::string quantity_formatter::bracketed_quantity( const std::string &inner, bool colored )
{
    const std::string bracketed = "[" + inner + "]";
    const std::string shown = colored ? colorize( bracketed, c_light_gray ) : bracketed;
    return " " + shown;
}

std::string quantity_formatter::quantity_text( const item &it, unsigned int quantity )
{
    return it.is_measured_quantity() ? it.type->item_measure_prefix( quantity )
           : stack_size_to_string( quantity );
}

std::string quantity_formatter::name_with_quantity( const item &it, int count, bool show_single )
{
    const std::string name = it.tname( 1 );
    if( it.is_measured_quantity() || count > 1 || show_single ) {
        const std::string amount = quantity_text( it, count );
        return name + bracketed_quantity( amount, false );
    }
    return name;
}

itype_id quantity_formatter::charge_material( const itype_id &tool )
{
    const item it( tool );
    if( it.count_by_charges() ) {
        return tool;
    }
    if( it.has_flag( flag_USE_UPS ) || it.has_flag( flag_USES_BIONIC_POWER ) ) {
        return itype_battery;
    }
    itype_id ammo = it.ammo_default();
    const itype_id magazine = it.magazine_default();
    if( ammo.is_null() && !magazine.is_null() && item::type_is_defined( magazine ) ) {
        const item magazine_item( magazine );
        ammo = magazine_item.ammo_default();
    }
    if( ammo.is_null() && it.type->tool && !it.type->tool->ammo_id.empty() ) {
        const ammotype &tool_ammo = *it.type->tool->ammo_id.begin();
        ammo = tool_ammo->default_ammotype();
    }
    return ammo;
}

bool quantity_formatter::is_battery_charge( const item &it )
{
    return it.is_ammo() && it.ammo_type() == ammo_battery;
}

std::string quantity_formatter::ammo_amount_text( const itype_id &ammo, int count )
{
    if( ammo.is_null() ) {
        return stack_size_to_string( count );
    }
    const item it( ammo );
    if( is_battery_charge( it ) ) {
        return string_format( _( "%d kJ" ), count );
    }
    const std::string amount = quantity_text( it, count );
    const std::string material = it.type->nname( 1 );
    //~ %1$s: amount such as 6 g or x5, %2$s: name of the ammo or material
    return string_format( pgettext( "amount and material", "%1$s %2$s" ), amount, material );
}

std::string quantity_formatter::tool_charges_text( const itype_id &tool, int count )
{
    const itype_id material = charge_material( tool );
    return ammo_amount_text( material, count );
}

std::string quantity_formatter::current_max_text( int current, int maximum,
        const itype_id &material, bool with_name )
{
    if( !material.is_null() ) {
        const item it( material );
        if( is_battery_charge( it ) ) {
            return string_format( _( "%d/%d kJ" ), current, maximum );
        }
        if( it.is_measured_quantity() ) {
            const std::string current_text = quantity_text( it, current );
            const std::string maximum_text = quantity_text( it, maximum );
            std::string ret = string_format( "%s/%s", current_text, maximum_text );
            if( with_name ) {
                ret += " " + it.type->nname( 1 );
            }
            return ret;
        }
    }
    return string_format( "%d/%d", current, maximum );
}

std::string quantity_formatter::portion_text( int part, int total, const itype_id &material,
        bool with_name )
{
    if( material.is_null() ) {
        const std::string part_text = std::to_string( part );
        const std::string total_text = std::to_string( total );
        return string_format( pgettext( "count", "%1$s of %2$s" ), part_text, total_text );
    }
    const item it( material );
    if( is_battery_charge( it ) ) {
        return string_format( _( "%d of %d kJ" ), part, total );
    }
    const std::string part_text = it.type->item_measure_prefix( part );
    const std::string total_text = it.type->item_measure_prefix( total );
    std::string ret = string_format( pgettext( "count", "%1$s of %2$s" ), part_text, total_text );
    if( with_name ) {
        ret += " " + it.type->nname( 1 );
    }
    return ret;
}

std::string quantity_formatter::count_with_amount( int count, const itype_id &material )
{
    const item it( material );
    std::string ret = std::to_string( count );
    if( it.is_measured_quantity() ) {
        const std::string amount = quantity_text( it, count );
        ret += bracketed_quantity( amount, false );
    }
    return ret;
}
