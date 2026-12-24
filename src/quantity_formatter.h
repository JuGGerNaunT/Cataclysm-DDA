#pragma once
#ifndef CATA_SRC_QUANTITY_FORMATTER_H
#define CATA_SRC_QUANTITY_FORMATTER_H

#include <string>

#include "type_id.h"

class item;

/** Builds every text that tells the player how much of something there is. */
class quantity_formatter
{
    public:
        /**
         * Wraps quantity text in square brackets with a leading space, optionally colored.
         * Example: "x3" returns " [x3]".
         */
        static std::string bracketed_quantity( const std::string &inner, bool colored );
        /**
         * Formats a quantity of the item as a measure or as a plain number.
         * Example: 3 hammers return "x3", 200 charges of charcoal return "208g".
         */
        static std::string quantity_text( const item &it, unsigned int quantity );
        /**
         * Name of the item followed by its quantity. A single countable item stays bare
         * unless show_single is set.
         * Example: "hammer [x3]", "hammer" for one, "hammer [x1]" for one with show_single,
         * "charcoal [208g]".
         */
        static std::string name_with_quantity( const item &it, int count,
                                               bool show_single = false );
        /**
         * The material that charges of a tool stand for, or a null id if there is none.
         * Example: the charcoal smoker returns charcoal, a flashlight returns battery.
         */
        static itype_id charge_material( const itype_id &tool );
        /**
         * An amount of ammo or material in the unit the player knows.
         * Example: "6.24g charcoal", "x6 nail", "6 kJ" for battery, "x6" without a material.
         */
        static std::string ammo_amount_text( const itype_id &ammo, int count );
        /**
         * The amount of ammo or material that the charges of a tool stand for.
         * Example: 6 charges of the charcoal smoker return "6.24g charcoal".
         */
        static std::string tool_charges_text( const itype_id &tool, int count );
        /**
         * A current/maximum pair. The material is named only if measured and with_name is set.
         * Example: "15/17", "156g/2.08kg charcoal", "5/10 kJ" for battery.
         */
        static std::string current_max_text( int current, int maximum, const itype_id &material,
                                             bool with_name );
        /**
         * A part out of a total, such as a selection or what is consumed.
         * Example: "2 of 5", "6.24g of 208g charcoal", "6 of 50 kJ" for battery.
         */
        static std::string portion_text( int part, int total, const itype_id &material,
                                         bool with_name );
        /**
         * A count, followed by what it measures if the material is measured.
         * Example: 200 charcoal returns "200 [208g]", 200 nails return "200".
         */
        static std::string count_with_amount( int count, const itype_id &material );

    private:
        /** Whether the item's charges are battery power. Example: true for a battery charge. */
        static bool is_battery_charge( const item &it );
};

#endif // CATA_SRC_QUANTITY_FORMATTER_H
