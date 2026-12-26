#pragma once
#ifndef CATA_SRC_RNG_H
#define CATA_SRC_RNG_H

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iterator>
#include <optional>
#include <random>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "coords_fwd.h"
#include "units.h"

class map;
class time_duration;
template<typename Tripoint>
class tripoint_range;

using cata_default_random_engine = std::minstd_rand0;

// Owns the global random engine.
class Random
{
    public:
        // Portable mode gives the same results for a seed on every platform.
        // Off by default: the standard library distributions are used.
        static void set_portable_mode( bool portable );
        static void set_seed( unsigned int seed );

        // Debugging aid for finding where two runs diverge: a running hash over every
        // value generated, with the function and its parameters.
        static void reset_history();
        static uint64_t history_hash();
        static uint64_t history_count();
        // Print every generated value to stdout.
        static void set_trace( bool trace );
        static unsigned int bits();
        static int uniform_int( int lo, int hi );
        static double uniform_real( double lo, double hi );
        static double normal( double mean, double stddev );
        static double exponential( double lambda );
        static double chi_squared( double trial_num );
        static int poisson( double mean );
        static int binomial( int trials, double probability );
        static int discrete( const std::vector<double> &weights );
        // Returns a value in [lo, hi] from a separate generator seeded with the given seed.
        static uint64_t seeded_uint64( unsigned int seed, uint64_t lo, uint64_t hi );
        // Returns uniform ints in [lo, hi] from a separate engine seeded with the given seed.
        static std::vector<int> sequence( size_t count, int lo, int hi, int seed );

        template<typename RandomIt>
        static void shuffle( const RandomIt &first, const RandomIt &last ) {
            if( !portable_mode ) {
                std::shuffle( first, last, engine() );
                return;
            }
            const int count = static_cast<int>( last - first );
            for( int i = count - 1; i > 0; --i ) {
                std::iter_swap( first + i, first + uniform_int( 0, i ) );
            }
        }

        // Remembers the engine state, so that the same values can be generated again.
        class snapshot
        {
            public:
                // NOLINTNEXTLINE(cata-determinism)
                snapshot() : saved( engine() ), saved_hash( hash ), saved_count( count ) {}
                void restore() const {
                    engine() = saved;
                    hash = saved_hash;
                    count = saved_count;
                }
            private:
                cata_default_random_engine saved;
                uint64_t saved_hash;
                uint64_t saved_count;
        };

    private:
        static constexpr uint64_t initial_hash = 14695981039346656037ULL;
        inline static bool portable_mode = false;
        inline static bool tracing = false;
        inline static uint64_t hash = initial_hash;
        inline static uint64_t count = 0;
        static void record( const char *kind, double a, double b, double result );
        static cata_default_random_engine &engine();
};

// All PRNG functions use an engine, see the C++11 <random> header
// By default, that engine is seeded by time on first call to such a function.
// If this function is called with a non-zero seed then the engine will be
// seeded (or re-seeded) with the given seed.
void rng_set_engine_seed( unsigned int seed );

// Random value over the whole unsigned int range.
unsigned int rng_bits();

// Random integer in [lo, hi].
int rng( int lo, int hi );
// Poisson distributed value with the given mean.
int rng_poisson( double mean );
// Number of successes in the given number of trials.
int rng_binomial( int trials, double probability );
// Returns an index into weights, chosen with probability proportional to its weight.
int rng_discrete( const std::vector<double> &weights );
// Returns a value in [lo, hi] from a generator seeded with the given seed.
// The same seed always gives the same value.
uint64_t rng_seeded_uint64( unsigned int seed, uint64_t lo, uint64_t hi );

// Shuffles the range [first, last).
template<typename RandomIt>
void rng_shuffle( const RandomIt &first, const RandomIt &last )
{
    Random::shuffle( first, last );
}
// Random real number between lo and hi.
double rng_float( double lo, double hi );

// Same as above, for quantities with units.
template<typename U>
units::quantity<double, U> rng_float( units::quantity<double, U> lo,
                                      units::quantity<double, U> hi )
{
    return { rng_float( lo.value(), hi.value() ), U{} };
}

// Random angle in a full circle.
units::angle random_direction();

// True with a probability of 1 / chance; always true if chance <= 1.
bool one_in( int chance );
// Same as one_in, with the duration in turns as the chance.
bool one_turn_in( const time_duration &duration );
// True with a probability of x / y.
bool x_in_y( double x, double y );
// Sum of rolling `number` dice with `sides` sides each.
int dice( int number, int sides );

// Returns x + x_in_y( x-int(x), 1 )
int roll_remainder( double value );
// Same as above, for float.
inline int roll_remainder( float value )
{
    return roll_remainder( static_cast<double>( value ) );
}

// DJB2 hash of a string, used for world seeding.
int djb2_hash( const unsigned char *input );

// Generates a deterministic sequence of uniform ints.
// Note that this doesn't use or modify the global rng state but uses the seed given as parameter.
// @param count length of sequence to generate
// @param lo minimum value in sequence
// @param hi maximum value in sequence
// @param seed seed to use
// @returns deterministic vector of uniform ints
std::vector<int> rng_sequence( size_t count, int lo, int hi, int seed = 42 );

// Normally distributed value centered between lo and hi, clamped to them.
double rng_normal( double lo, double hi );

// Same as above, with lo = 0.
inline double rng_normal( double hi )
{
    return rng_normal( 0.0, hi );
}

// Chance that a normal roll is at least `difficulty`.
float normal_roll_chance( float center, float stddev, float difficulty );

// Normally distributed value.
double normal_roll( double mean, double stddev );

// Chi-squared value with `trial_num` degrees of freedom.
double chi_squared_roll( double trial_num );

// Exponentially distributed value with the given minimum and mean.
double rng_exponential( double min, double mean );

// Same as above, with a minimum of 0.
inline double rng_exponential( double mean )
{
    return rng_exponential( 0.0, mean );
}

// Exponentially distributed value with rate `lambda`.
double exponential_roll( double lambda );

// Return a random string of [A-Za-z] characters of the given length
std::string random_string( size_t length );

/**
 * Returns a random entry in the container.
 * The container must have a `size()` function and must support iterators as usual.
 * For empty containers it returns the given default object.
 * `C` is the container type,
 * `D` is the type of the default value (which may differ from the return type)
 * `V` is the type of the elements in the container.
 * Note that this function does not return a reference because the default value could be
 * a temporary object that is not valid after this function has left:
 * \code random_entry( vect, std::string("default") ); \endcode
 */
template<typename C, typename D, typename V = typename C::value_type>
inline V random_entry( const C &container, D default_value )
{
    if( container.empty() ) {
        return default_value;
    }
    auto iter = container.begin();
    std::advance( iter, rng( 0, container.size() - 1 ) );
    return *iter;
}
/**
 * Same as above but returns a reference to the chosen entry (if the container
 * is not empty) or an empty `optional` object (if the container is empty).
 * This function handles empty containers without requiring an instance of the
 * contained type when container is empty.
 */
template<typename C>
inline auto random_entry_opt( C &container ) ->
std::optional<decltype( std::ref( *container.begin() ) )>
{
    if( container.empty() ) {
        return std::nullopt;
    }
    auto iter = container.begin();
    std::advance( iter, rng( 0, container.size() - 1 ) );
    return std::ref( *iter );
}
/**
 * Same as above, but returns a default constructed value if the container
 * is empty.
 */
template<typename C, typename V = typename C::value_type>
inline V random_entry( const C &container )
{
    if( container.empty() ) {
        return V();
    }
    typename C::const_iterator iter = container.begin();
    std::advance( iter, rng( 0, container.size() - 1 ) );
    return *iter;
}

template<typename ...T>
class is_std_array_helper : public std::false_type
{
};
template<typename T, std::size_t N>
class is_std_array_helper<std::array<T, N>> : public std::true_type
{
};
template<typename T>
class is_std_array : public is_std_array_helper<std::decay_t<T>>
{
};

/**
 * Same as above, but with a statically allocated default value (using the default
 * constructor). This allows to return a reference, either into the given container
 * or to the default value.
 */
template<typename C, typename V = typename C::value_type>
inline std::enable_if_t < !is_std_array<C>::value,
       const V & > random_entry_ref( const C &container )
{
    if( container.empty() ) {
        static const V default_value = V();
        return default_value;
    }
    auto iter = container.begin();
    std::advance( iter, rng( 0, container.size() - 1 ) );
    return *iter;
}
// Same as above, for a std::array, which is never empty.
template<typename V, std::size_t N>
inline const V &random_entry_ref( const std::array<V, N> &container )
{
    static_assert( N > 0, "Need a non-empty array to get a random value from it" );
    return container[rng( 0, N - 1 )];
}
/**
 * Returns a random entry in the container and removes it from the container.
 * The container must not be empty!
 */
template<typename C, typename V = typename C::value_type>
inline V random_entry_removed( C &container )
{
    auto iter = container.begin();
    std::advance( iter, rng( 0, container.size() - 1 ) );
    V result = std::move( *iter ); // Copy because the original is removed and thereby destroyed
    container.erase( iter );
    return result;
}

/// Returns a range enclosing all valid points of the map.
tripoint_range<tripoint_bub_ms> points_in_range_bub( const map &m );
// Restricts the points to the specified Z level.
tripoint_range<tripoint_bub_ms> points_in_level_range( const map &m, int z );
/// Returns a random point in the given range that satisfies the given predicate ( if any ).
std::optional<tripoint_bub_ms> random_point( const tripoint_range<tripoint_bub_ms> &range,
        const std::function<bool( const tripoint_bub_ms & )> &predicate );
/// Same as other random_point with a range enclosing all valid points of the map.
std::optional<tripoint_bub_ms> random_point( const map &m,
        const std::function<bool( const tripoint_bub_ms & )> &predicate );
/// Same as random_point, limited to the specified Z level.
std::optional<tripoint_bub_ms> random_point_on_level( const map &m, int z,
        const std::function<bool( const tripoint_bub_ms & )> &predicate );

// A random coordinate within a map, excluding a border
int rng_map_coord( int border );
template<typename Point>
// A random point within a map, excluding a border
Point rng_map_point( int border = 0 )
{
    return { rng_map_coord( border ), rng_map_coord( border ) };
}
// A random tripoint within a map, with a given z coordinate, excluding a border
template<typename Tripoint>
Tripoint rng_map_point( int border, int z )
{
    return { rng_map_coord( border ), rng_map_coord( border ), z };
}


#endif // CATA_SRC_RNG_H
