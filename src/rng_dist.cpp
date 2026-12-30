#include "rng.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <limits>
#include <random>
#include <vector>

#include "cata_assert.h"
#include "cata_utility.h"
#include "debug.h"

namespace
{

// Random values from the standard library distributions.
// The algorithms behind them are chosen by each standard library implementation,
// so results for the same seed differ between platforms.
class platform_rng
{
    public:
        static unsigned int uint_bits( cata_default_random_engine &eng );
        static int uniform_int( cata_default_random_engine &eng, int lo, int hi );
        static double uniform_real( cata_default_random_engine &eng, double lo, double hi );
        static double normal( cata_default_random_engine &eng, double mean, double stddev );
        static double exponential( cata_default_random_engine &eng, double lambda );
        static double chi_squared( cata_default_random_engine &eng, double trial_num );
        static int poisson( cata_default_random_engine &eng, double mean );
        static int binomial( cata_default_random_engine &eng, int trials, double probability );
        static int discrete( cata_default_random_engine &eng, const std::vector<double> &weights );
        static uint64_t seeded_uint64( unsigned int seed, uint64_t lo, uint64_t hi );
};

// Random values from Cataclysm's own distribution algorithms.
// They only use the raw engine output, which the C++ standard defines exactly,
// and plain arithmetic, so the same seed gives the same results on every platform.
class portable_rng
{
    public:
        static unsigned int uint_bits( cata_default_random_engine &eng );
        static int uniform_int( cata_default_random_engine &eng, int lo, int hi );
        static double uniform_real( cata_default_random_engine &eng, double lo, double hi );
        static double normal( cata_default_random_engine &eng, double mean, double stddev );
        static double exponential( cata_default_random_engine &eng, double lambda );
        static double chi_squared( cata_default_random_engine &eng, double trial_num );
        static int poisson( cata_default_random_engine &eng, double mean );
        static int binomial( cata_default_random_engine &eng, int trials, double probability );
        static int discrete( cata_default_random_engine &eng, const std::vector<double> &weights );
        static uint64_t seeded_uint64( unsigned int seed, uint64_t lo, uint64_t hi );

    private:
        static constexpr double ln_2 = 0.693147180559945309417232121458;
        static constexpr double sqrt_half = 0.707106781186547524400844362105;
        static constexpr uint64_t engine_span = cata_default_random_engine::max() -
                                                cata_default_random_engine::min() + 1;
        static constexpr uint64_t engine_span_squared = engine_span * engine_span;

        // One raw engine value, shifted to [0, engine_span).
        static uint64_t raw( cata_default_random_engine &eng );
        // A uniform integer in [0, bound), for 0 < bound <= engine_span_squared.
        // Values that would make some results more likely are drawn again.
        static uint64_t below( cata_default_random_engine &eng, uint64_t bound );
        // A uniform double in [0, 1).
        static double unit_interval( cata_default_random_engine &eng );
        // Marsaglia and Tsang's method, with the usual boost for shapes below 1.
        static double gamma( cata_default_random_engine &eng, double shape );
        // Natural logarithm of ( 1 + s ) / ( 1 - s ), for |s| below 0.18.
        static double log_series( double s );
        // Natural logarithm that rounds the same way with every standard library.
        static double natural_log( double x );
        // natural_log( 1 + x ) that keeps its precision for x near zero.
        static double natural_log1p( double x );
};

} // namespace

unsigned int platform_rng::uint_bits( cata_default_random_engine &eng )
{
    // Whole uint range.
    static std::uniform_int_distribution<unsigned int> dist;
    return dist( eng );
}

int platform_rng::uniform_int( cata_default_random_engine &eng, int lo, int hi )
{
    static std::uniform_int_distribution<int> dist;
    return dist( eng, std::uniform_int_distribution<>::param_type( lo, hi ) );
}

double platform_rng::uniform_real( cata_default_random_engine &eng, double lo, double hi )
{
    static std::uniform_real_distribution<double> dist;
    return dist( eng, std::uniform_real_distribution<>::param_type( lo, hi ) );
}

double platform_rng::normal( cata_default_random_engine &eng, double mean, double stddev )
{
    static std::normal_distribution<double> dist;
    // Clear cached state -- some implementations (Box-Muller) generate pairs
    // and cache the spare, which survives engine re-seeding.
    dist.reset();
    return dist( eng, std::normal_distribution<>::param_type( mean, stddev ) );
}

double platform_rng::exponential( cata_default_random_engine &eng, double lambda )
{
    static std::exponential_distribution<double> dist;
    dist.reset();
    return dist( eng, std::exponential_distribution<>::param_type( lambda ) );
}

double platform_rng::chi_squared( cata_default_random_engine &eng, double trial_num )
{
    static std::chi_squared_distribution<double> dist;
    // chi_squared internally uses gamma_distribution which may cache state.
    dist.reset();
    return dist( eng, std::chi_squared_distribution<>::param_type( trial_num ) );
}

int platform_rng::poisson( cata_default_random_engine &eng, double mean )
{
    std::poisson_distribution<int> dist( mean );
    return dist( eng );
}

int platform_rng::binomial( cata_default_random_engine &eng, int trials, double probability )
{
    std::binomial_distribution<int> dist( trials, probability );
    return dist( eng );
}

int platform_rng::discrete( cata_default_random_engine &eng, const std::vector<double> &weights )
{
    std::discrete_distribution<int> dist( weights.begin(), weights.end() );
    return dist( eng );
}

uint64_t platform_rng::seeded_uint64( unsigned int seed, uint64_t lo, uint64_t hi )
{
    // uniform_int_distribution always returns zero when the random engine is
    // cata_default_random_engine aka std::minstd_rand0 and the seed is small,
    // so std::mt19937 is used instead. This engine is deterministically seeded,
    // so acceptable.
    // NOLINTNEXTLINE(cata-determinism)
    std::mt19937 generator( seed );
    std::uniform_int_distribution<uint64_t> dist( lo, hi );
    return dist( generator );
}

unsigned int portable_rng::uint_bits( cata_default_random_engine &eng )
{
    return static_cast<unsigned int>( below( eng, uint64_t( 1 ) << 32 ) );
}

int portable_rng::uniform_int( cata_default_random_engine &eng, int lo, int hi )
{
    const uint64_t span = static_cast<uint64_t>( static_cast<int64_t>( hi ) - lo ) + 1;
    return static_cast<int>( lo + static_cast<int64_t>( below( eng, span ) ) );
}

double portable_rng::uniform_real( cata_default_random_engine &eng, double lo, double hi )
{
    return lo + unit_interval( eng ) * ( hi - lo );
}

double portable_rng::normal( cata_default_random_engine &eng, double mean, double stddev )
{
    double u;
    double v;
    double s;
    do {
        u = 2.0 * unit_interval( eng ) - 1.0;
        v = 2.0 * unit_interval( eng ) - 1.0;
        s = u * u + v * v;
    } while( s >= 1.0 || s == 0.0 );
    return mean + stddev * u * std::sqrt( -2.0 * natural_log( s ) / s );
}

double portable_rng::exponential( cata_default_random_engine &eng, double lambda )
{
    return -natural_log( 1.0 - unit_interval( eng ) ) / lambda;
}

double portable_rng::chi_squared( cata_default_random_engine &eng, double trial_num )
{
    return 2.0 * gamma( eng, trial_num / 2.0 );
}

int portable_rng::poisson( cata_default_random_engine &eng, double mean )
{
    if( !( mean > 0.0 ) || !std::isfinite( mean ) ) {
        return 0;
    }
    if( mean < 10.0 ) {
        // Knuth's multiplication method.
        const double limit = portable_exp( -mean );
        int count = 0;
        double product = 1.0 - unit_interval( eng );
        while( product > limit ) {
            ++count;
            product *= 1.0 - unit_interval( eng );
        }
        return count;
    }
    // Hörmann's transformed rejection with squeeze (PTRS).
    const double slam = std::sqrt( mean );
    const double loglam = natural_log( mean );
    const double b = 0.931 + 2.53 * slam;
    const double a = -0.059 + 0.02483 * b;
    const double invalpha = 1.1239 + 1.1328 / ( b - 3.4 );
    const double vr = 0.9277 - 3.6224 / ( b - 2 );
    while( true ) {
        const double u = unit_interval( eng ) - 0.5;
        const double v = unit_interval( eng );
        const double us = 0.5 - std::fabs( u );
        const double k = std::floor( ( 2 * a / us + b ) * u + mean + 0.43 );
        if( us >= 0.07 && v <= vr ) {
            return static_cast<int>( k );
        }
        if( k < 0 || ( us < 0.013 && v > us ) ) {
            continue;
        }
        if( natural_log( v ) + natural_log( invalpha ) - natural_log( a / ( us * us ) + b ) <=
            -mean + k * loglam - std::lgamma( k + 1 ) ) {
            return static_cast<int>( k );
        }
    }
}

int portable_rng::binomial( cata_default_random_engine &eng, int trials, double probability )
{
    if( trials <= 0 || !( probability > 0.0 ) ) {
        return 0;
    }
    if( probability >= 1.0 ) {
        return trials;
    }
    const bool flipped = probability > 0.5;
    const double p = flipped ? 1.0 - probability : probability;
    const double log_q = natural_log1p( -p );
    if( log_q == 0.0 ) {
        // p is too small to ever produce a success.
        return flipped ? trials : 0;
    }
    int successes = 0;
    // A double, because a gap can be far larger than any integer type holds.
    double position = 0.0;
    while( true ) {
        const double gap = natural_log( 1.0 - unit_interval( eng ) ) / log_q;
        position += std::floor( gap ) + 1.0;
        if( position > trials ) {
            break;
        }
        ++successes;
    }
    return flipped ? trials - successes : successes;
}

int portable_rng::discrete( cata_default_random_engine &eng, const std::vector<double> &weights )
{
    double total = 0.0;
    for( const double weight : weights ) {
        total += std::max( weight, 0.0 );
    }
    if( total <= 0.0 ) {
        return 0;
    }
    const double target = unit_interval( eng ) * total;
    double accumulated = 0.0;
    int last_positive = 0;
    for( std::size_t i = 0; i < weights.size(); ++i ) {
        if( weights[i] <= 0.0 ) {
            continue;
        }
        accumulated += weights[i];
        last_positive = static_cast<int>( i );
        if( target < accumulated ) {
            return last_positive;
        }
    }
    return last_positive;
}

uint64_t portable_rng::seeded_uint64( unsigned int seed, uint64_t lo, uint64_t hi )
{
    // NOLINTNEXTLINE(cata-determinism)
    std::mt19937 generator( seed );
    const uint64_t span = hi - lo + 1;
    uint64_t value;
    if( span == 0 ) {
        // The whole uint64_t range.
        value = ( uint64_t( generator() ) << 32 ) | generator();
    } else {
        // Values below this threshold would make some results more likely.
        const uint64_t threshold = ( 0 - span ) % span;
        do {
            value = ( uint64_t( generator() ) << 32 ) | generator();
        } while( value < threshold );
        value %= span;
    }
    return lo + value;
}

uint64_t portable_rng::raw( cata_default_random_engine &eng )
{
    return static_cast<uint64_t>( eng() ) - cata_default_random_engine::min();
}

uint64_t portable_rng::below( cata_default_random_engine &eng, uint64_t bound )
{
    if( bound <= engine_span ) {
        const uint64_t limit = engine_span - engine_span % bound;
        uint64_t value;
        do {
            value = raw( eng );
        } while( value >= limit );
        return value % bound;
    }
    cata_assert( bound <= engine_span_squared );
    const uint64_t limit = engine_span_squared - engine_span_squared % bound;
    uint64_t value;
    do {
        value = raw( eng ) * engine_span;
        value += raw( eng );
    } while( value >= limit );
    return value % bound;
}

double portable_rng::unit_interval( cata_default_random_engine &eng )
{
    double value;
    do {
        uint64_t bits = raw( eng ) * engine_span;
        bits += raw( eng );
        value = static_cast<double>( bits ) / static_cast<double>( engine_span_squared );
    } while( value >= 1.0 );
    return value;
}

double portable_rng::gamma( cata_default_random_engine &eng, double shape )
{
    if( shape <= 0.0 ) {
        return 0.0;
    }
    if( shape < 1.0 ) {
        const double boost = portable_exp( natural_log( 1.0 - unit_interval( eng ) ) / shape );
        return gamma( eng, shape + 1.0 ) * boost;
    }
    const double d = shape - 1.0 / 3.0;
    const double c = 1.0 / std::sqrt( 9.0 * d );
    while( true ) {
        double x;
        double v;
        do {
            x = normal( eng, 0.0, 1.0 );
            v = 1.0 + c * x;
        } while( v <= 0.0 );
        v = v * v * v;
        const double u = 1.0 - unit_interval( eng );
        if( natural_log( u ) < 0.5 * x * x + d - d * v + d * natural_log( v ) ) {
            return d * v;
        }
    }
}

double portable_rng::log_series( double s )
{
    const double square = s * s;
    double sum = 0.0;
    for( int power = 19; power >= 1; power -= 2 ) {
        sum = sum * square + 1.0 / power;
    }
    return 2.0 * s * sum;
}

double portable_rng::natural_log( double x )
{
    if( x <= 0.0 ) {
        return -std::numeric_limits<double>::infinity();
    }
    int exponent = 0;
    double mantissa = std::frexp( x, &exponent );
    if( mantissa < sqrt_half ) {
        mantissa *= 2.0;
        --exponent;
    }
    return exponent * ln_2 + log_series( ( mantissa - 1.0 ) / ( mantissa + 1.0 ) );
}

double portable_rng::natural_log1p( double x )
{
    if( std::fabs( x ) < 0.29 ) {
        return log_series( x / ( 2.0 + x ) );
    }
    return natural_log( 1.0 + x );
}

cata_default_random_engine &Random::engine()
{
    // NOLINTNEXTLINE(cata-determinism)
    static cata_default_random_engine eng(
        std::chrono::high_resolution_clock::now().time_since_epoch().count() );
    return eng;
}

template<typename T>
T Random::record( T value, const char *kind )
{
    static_assert( sizeof( T ) <= sizeof( uint64_t ), "value does not fit the history hash" );
    uint64_t bits = 0;
    std::memcpy( &bits, &value, sizeof( T ) );
    draw_hash = ( draw_hash ^ bits ) * 1099511628211ULL;
    draw_hash ^= draw_hash >> 32;
    ++draw_count;
    if( tracing ) {
        const std::streamsize precision = std::cout.precision( 17 );
        std::cout << "RNG|" << draw_count << "|" << kind << "|" << value << std::endl;
        std::cout.precision( precision );
#if defined(BACKTRACE)
        if( draw_count >= 513566 && draw_count <= 513576 ) {
            std::cout << "STACK|begin|" << draw_count << std::endl;
            debug_write_backtrace( std::cout );
            std::cout << "STACK|end|" << draw_count << std::endl;
        }
#endif
    }
    return value;
}

void Random::reset_history()
{
    draw_hash = initial_history_hash;
    draw_count = 0;
}

uint64_t Random::history_hash()
{
    return draw_hash;
}

uint64_t Random::history_count()
{
    return draw_count;
}

void Random::set_seed( unsigned int seed )
{
    if( seed != 0 ) {
        engine().seed( seed );
    }
}

unsigned int Random::bits()
{
    return record( portable_mode ? portable_rng::uint_bits( engine() ) :
                   platform_rng::uint_bits( engine() ) );
}

int Random::uniform_int( int lo, int hi )
{
    return record( portable_mode ? portable_rng::uniform_int( engine(), lo, hi ) :
                   platform_rng::uniform_int( engine(), lo, hi ) );
}

double Random::uniform_real( double lo, double hi )
{
    return record( portable_mode ? portable_rng::uniform_real( engine(), lo, hi ) :
                   platform_rng::uniform_real( engine(), lo, hi ) );
}

double Random::normal( double mean, double stddev )
{
    return record( portable_mode ? portable_rng::normal( engine(), mean, stddev ) :
                   platform_rng::normal( engine(), mean, stddev ) );
}

double Random::exponential( double lambda )
{
    return record( portable_mode ? portable_rng::exponential( engine(), lambda ) :
                   platform_rng::exponential( engine(), lambda ) );
}

double Random::chi_squared( double trial_num )
{
    return record( portable_mode ? portable_rng::chi_squared( engine(), trial_num ) :
                   platform_rng::chi_squared( engine(), trial_num ) );
}

int Random::poisson( double mean )
{
    return record( portable_mode ? portable_rng::poisson( engine(), mean ) :
                   platform_rng::poisson( engine(), mean ) );
}

int Random::binomial( int trials, double probability )
{
    return record( portable_mode ? portable_rng::binomial( engine(), trials, probability ) :
                   platform_rng::binomial( engine(), trials, probability ) );
}

int Random::discrete( const std::vector<double> &weights )
{
    return record( portable_mode ? portable_rng::discrete( engine(), weights ) :
                   platform_rng::discrete( engine(), weights ) );
}

void Random::set_portable_mode( bool portable )
{
    portable_mode = portable;
}

uint64_t Random::seeded_uint64( unsigned int seed, uint64_t lo, uint64_t hi )
{
    return record( portable_mode ? portable_rng::seeded_uint64( seed, lo, hi ) :
                   platform_rng::seeded_uint64( seed, lo, hi ) );
}

std::vector<int> Random::sequence( std::size_t count, int lo, int hi, int seed )
{
    std::vector<int> result;
    result.reserve( count );

    // NOLINTNEXTLINE(cata-determinism)
    cata_default_random_engine eng( static_cast<uint32_t>( seed ) );
    for( std::size_t i = 0; i < count; i++ ) {
        result.push_back( record( portable_mode ? portable_rng::uniform_int( eng, lo, hi ) :
                                  platform_rng::uniform_int( eng, lo, hi ) ) );
    }
    return result;
}
