#include <algorithm>
#include <functional>
#include <initializer_list>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "avatar.h"
#include "cata_catch.h"
#include "cata_utility.h"
#include "coordinates.h"
#include "inventory_ui.h"
#include "item.h"
#include "item_location.h"
#include "map.h"
#include "map_helpers.h"
#include "map_selector.h"
#include "output.h"
#include "player_helpers.h"
#include "point.h"
#include "pocket_type.h"
#include "quantity_formatter.h"
#include "ret_val.h"
#include "type_id.h"

class Character;
class item_category;

static const itype_id itype_backpack( "backpack" );
static const itype_id itype_bag_plastic( "bag_plastic" );
static const itype_id itype_box_snack( "box_snack" );
static const itype_id itype_charcoal( "charcoal" );
static const itype_id itype_flour( "flour" );
static const itype_id itype_glockmag( "glockmag" );
static const itype_id itype_hammer( "hammer" );
static const itype_id itype_knife_hunting( "knife_hunting" );
static const itype_id itype_protein_bar_peanut( "protein_bar_peanut" );
static const itype_id itype_wrapper_bar( "wrapper_bar" );

namespace
{
class counting_preset : public inventory_selector_preset
{
    public:
        explicit counting_preset( std::function<bool( const item & )> shows ) :
            shows( std::move( shows ) ) {}
        bool is_shown( const item_location &loc ) const override {
            ++asked[loc.get_item()];
            return shows( *loc );
        }
        mutable std::map<const item *, int> asked;
    private:
        std::function<bool( const item & )> shows;
};

class layout_selector : public inventory_selector
{
    public:
        using inventory_selector::inventory_selector;
        using inventory_selector::get_all_columns;
};

std::vector<std::string> layout_of( const layout_selector &selector )
{
    std::vector<std::string> out;
    for( const inventory_column *col : selector.get_all_columns() ) {
        for( const inventory_entry *e : col->get_entries( []( const inventory_entry & en ) {
        return en.is_item();
        }, true ) ) {
            out.push_back( e->any_item()->typeId().str() + " top=" +
                           ( e->topmost_parent ? e->topmost_parent->typeId().str() : "none" ) +
                           " indent=" + std::to_string( e->indent ) +
                           " chevron=" + ( e->chevron ? "yes" : "no" ) );
        }
    }
    return out;
}

void check_asked_once( const counting_preset &preset )
{
    for( const auto &[it, n] : preset.asked ) {
        CAPTURE( it->typeId() );
        CHECK( n == 1 );
    }
}

class mode_preset : public inventory_selector_preset
{
    public:
        explicit mode_preset( inventory_selector::uimode mode ) {
            state.uimode = mode;
            save_state = &state;
        }
    private:
        inventory_selector_save_state state;
};

class haul_selector_probe : public inventory_haul_selector
{
    public:
        using inventory_haul_selector::inventory_haul_selector;
        using inventory_multiselector::to_use;
};
} // namespace

TEST_CASE( "inventory_selector_asks_the_preset_once_per_item", "[inventory][ui]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms pos = u.pos_bub();

    GIVEN( "backpack with a hammer and a knife" ) {
        item pack( itype_backpack );
        REQUIRE( pack.put_in( item( itype_hammer ), pocket_type::CONTAINER ).success() );
        REQUIRE( pack.put_in( item( itype_knife_hunting ), pocket_type::CONTAINER ).success() );
        REQUIRE_FALSE( here.add_item( pos, pack ).is_null() );

        WHEN( "every item shown" ) {
            counting_preset preset( return_true<item> );
            layout_selector selector( u, preset );
            selector.add_map_items( pos );
            THEN( "all three listed, each asked once" ) {
                CHECK( selector.item_entry_count() == 3 );
                CHECK( preset.asked.size() == 3 );
                check_asked_once( preset );
                CHECK( layout_of( selector ) == std::vector<std::string> {
                    "backpack top=none indent=0 chevron=yes",
                    "knife_hunting top=backpack indent=2 chevron=no",
                    "hammer top=backpack indent=2 chevron=no"
                } );
            }
        }
        WHEN( "backpack is hidden" ) {
            counting_preset preset( []( const item & it ) {
                return it.typeId() != itype_backpack;
            } );
            layout_selector selector( u, preset );
            selector.add_map_items( pos );
            THEN( "only contents listed, each item asked once" ) {
                CHECK( selector.item_entry_count() == 2 );
                check_asked_once( preset );
                CHECK( layout_of( selector ) == std::vector<std::string> {
                    "knife_hunting top=none indent=0 chevron=no",
                    "hammer top=none indent=0 chevron=no"
                } );
            }
        }
    }
    GIVEN( "backpack with plastic bag with hammer" ) {
        item bag( itype_bag_plastic );
        REQUIRE( bag.put_in( item( itype_hammer ), pocket_type::CONTAINER ).success() );
        item pack( itype_backpack );
        REQUIRE( pack.put_in( bag, pocket_type::CONTAINER ).success() );
        REQUIRE_FALSE( here.add_item( pos, pack ).is_null() );

        WHEN( "plastic bag in the middle hidden" ) {
            counting_preset preset( []( const item & it ) {
                return it.typeId() != itype_bag_plastic;
            } );
            layout_selector selector( u, preset );
            selector.add_map_items( pos );
            THEN( "backpack and hammer listed, each item asked once" ) {
                CHECK( selector.item_entry_count() == 2 );
                check_asked_once( preset );
                CHECK( layout_of( selector ) == std::vector<std::string> {
                    "backpack top=none indent=0 chevron=yes",
                    "hammer top=none indent=2 chevron=no"
                } );
            }
        }
    }
}

TEST_CASE( "haul_selector_skips_items_not_on_the_tile", "[inventory][ui]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms pos = u.pos_bub();
    const tripoint_bub_ms elsewhere = pos + tripoint_rel_ms( 1, 0, 0 );

    GIVEN( "haul list with a hammer here and a knife on the next tile" ) {
        item &hammer = here.add_item( pos, item( itype_hammer ) );
        item &knife = here.add_item( elsewhere, item( itype_knife_hunting ) );
        REQUIRE_FALSE( hammer.is_null() );
        REQUIRE_FALSE( knife.is_null() );
        std::vector<item_location> haul_list {
            item_location( map_cursor( &here, pos ), &hammer ),
            item_location( map_cursor( &here, elsewhere ), &knife )
        };

        WHEN( "haul selector applies the list" ) {
            haul_selector_probe selector( u );
            selector.add_map_items( pos );
            selector.apply_selection( haul_list );

            THEN( "only hammer is selected" ) {
                REQUIRE( selector.to_use.size() == 1 );
                CHECK( selector.to_use.front().first.get_item() == &hammer );
                CHECK( selector.to_use.front().second == 1 );
            }
        }
    }
}

TEST_CASE( "inventory_selector_keeps_contents_under_stacked_containers", "[inventory][ui]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms pos = u.pos_bub();

    item box( itype_box_snack );
    for( const std::string variant : {
             "chocolate", "chips", "chocolate"
         } ) {
        item bar( itype_protein_bar_peanut );
        bar.set_itype_variant( variant );
        item wrapper( itype_wrapper_bar );
        REQUIRE( wrapper.put_in( bar, pocket_type::CONTAINER ).success() );
        REQUIRE( box.put_in( wrapper, pocket_type::CONTAINER ).success() );
    }
    REQUIRE_FALSE( here.add_item( pos, box ).is_null() );

    mode_preset preset( inventory_selector::uimode::hierarchy );
    layout_selector selector( u, preset );
    selector.add_map_items( pos );

    int wrapper_rows = 0;
    int bar_rows = 0;
    for( inventory_column *col : selector.get_all_columns() ) {
        col->prepare_paging();
        const inventory_entry *wrapper_row = nullptr;
        for( const inventory_entry *e : col->get_entries( []( const inventory_entry & en ) {
        return en.is_item();
        } ) ) {
            if( e->any_item()->typeId() == itype_wrapper_bar ) {
                wrapper_row = e;
                wrapper_rows++;
            } else if( e->any_item()->typeId() == itype_protein_bar_peanut ) {
                bar_rows++;
                REQUIRE( wrapper_row != nullptr );
                CHECK( std::count( wrapper_row->locations.begin(), wrapper_row->locations.end(),
                                   e->any_item().parent_item() ) == 1 );
            }
        }
    }
    CHECK( wrapper_rows == 2 );
    CHECK( bar_rows == 3 );
}

TEST_CASE( "inventory_selector_category_mode_lists_items_by_their_category", "[inventory][ui]" )
{
    clear_avatar();
    clear_map();
    avatar &u = get_avatar();
    map &here = get_map();
    const tripoint_bub_ms pos = u.pos_bub();

    item box( itype_box_snack );
    for( const std::string variant : {
             "chocolate", "chips", "chocolate"
         } ) {
        item bar( itype_protein_bar_peanut );
        bar.set_itype_variant( variant );
        item wrapper( itype_wrapper_bar );
        REQUIRE( wrapper.put_in( bar, pocket_type::CONTAINER ).success() );
        REQUIRE( box.put_in( wrapper, pocket_type::CONTAINER ).success() );
    }
    REQUIRE_FALSE( here.add_item( pos, box ).is_null() );

    mode_preset preset( inventory_selector::uimode::categories );
    layout_selector selector( u, preset );
    selector.add_map_items( pos );

    int wrapper_rows = 0;
    int bar_rows = 0;
    for( inventory_column *col : selector.get_all_columns() ) {
        col->prepare_paging();
        std::set<const item_category *> finished;
        const item_category *current = nullptr;
        for( const inventory_entry *e : col->get_entries( []( const inventory_entry & en ) {
        return en.is_item();
        } ) ) {
            const item_category *cat = e->get_category_ptr();
            CHECK( cat == &e->any_item()->get_category_of_contents() );
            if( cat != current ) {
                CHECK( finished.count( cat ) == 0 );
                finished.insert( current );
                current = cat;
            }
            if( e->any_item()->typeId() == itype_wrapper_bar ) {
                wrapper_rows++;
            } else if( e->any_item()->typeId() == itype_protein_bar_peanut ) {
                bar_rows++;
            }
        }
    }
    CHECK( wrapper_rows == 2 );
    CHECK( bar_rows == 3 );
}

static std::string row_text( const std::vector<item_location> &locations )
{
    const inventory_selector_preset preset;
    const inventory_entry entry( locations );
    return remove_color_tags( preset.get_cell_text( entry, 0 ) );
}

TEST_CASE( "inventory_row_quantity", "[inventory][ui][quantity]" )
{
    clear_avatar();
    clear_map();
    map &here = get_map();
    const tripoint_bub_ms pos = get_avatar().pos_bub();
    const map_cursor cursor( &here, pos );

    const auto place = [&]( const item & it ) {
        item &placed = here.add_item( pos, it );
        REQUIRE_FALSE( placed.is_null() );
        return item_location( cursor, &placed );
    };

    SECTION( "count items" ) {
        const item_location first = place( item( itype_hammer ) );
        const item_location second = place( item( itype_hammer ) );
        const std::string name = remove_color_tags( first->tname( 1 ) );
        CHECK( row_text( { first } ) == name );
        CHECK( row_text( { first, second } ) == name + " [x2]" );
    }

    SECTION( "measured items" ) {
        const item_location first = place( item( itype_flour ) );
        const item_location second = place( item( itype_flour ) );
        const std::string name = remove_color_tags( first->tname( 1 ) );
        const std::string one = quantity_formatter::quantity_text( *first, 1 );
        const std::string two = quantity_formatter::quantity_text( *first, 2 );
        CHECK( row_text( { first } ) == name + " [" + one + "]" );
        CHECK( row_text( { first, second } ) == name + " [" + two + "]" );
    }

    SECTION( "charge items" ) {
        item charcoal( itype_charcoal );
        charcoal.charges = 100;
        const item_location loc = place( charcoal );
        const std::string name = remove_color_tags( loc->tname( 1 ) );
        const std::string one = quantity_formatter::quantity_text( *loc, 100 );
        const std::string two = quantity_formatter::quantity_text( *loc, 200 );
        CHECK( row_text( { loc } ) == name + " [" + one + "]" );
        CHECK( row_text( { loc, loc } ) == name + " [" + two + "]" );
    }

    SECTION( "stacked magazines keep their ammo and count" ) {
        const item_location first = place( item( itype_glockmag ) );
        const item_location second = place( item( itype_glockmag ) );
        CHECK_THAT( row_text( { first, second } ), Catch::EndsWith( "] [x2]" ) );
    }
}
