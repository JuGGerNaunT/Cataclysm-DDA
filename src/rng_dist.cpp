#include "rng.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <random>
#include <vector>

#include "cata_assert.h"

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
        static constexpr double two_pi = 6.283185307179586476925286766559;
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
    const double u1 = 1.0 - unit_interval( eng );
    const double u2 = unit_interval( eng );
    const double z = std::sqrt( -2.0 * std::log( u1 ) ) * std::cos( two_pi * u2 );
    return mean + stddev * z;
}

double portable_rng::exponential( cata_default_random_engine &eng, double lambda )
{
    return -std::log( 1.0 - unit_interval( eng ) ) / lambda;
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
        const double limit = std::exp( -mean );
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
    const double loglam = std::log( mean );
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
        if( std::log( v ) + std::log( invalpha ) - std::log( a / ( us * us ) + b ) <=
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
    const double log_q = std::log1p( -p );
    if( log_q == 0.0 ) {
        // p is too small to ever produce a success.
        return flipped ? trials : 0;
    }
    int successes = 0;
    // A double, because a gap can be far larger than any integer type holds.
    double position = 0.0;
    while( true ) {
        const double gap = std::log( 1.0 - unit_interval( eng ) ) / log_q;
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
        const double boost = std::pow( 1.0 - unit_interval( eng ), 1.0 / shape );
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
        if( std::log( u ) < 0.5 * x * x + d - d * v + d * std::log( v ) ) {
            return d * v;
        }
    }
}

cata_default_random_engine &Random::engine()
{
    // NOLINTNEXTLINE(cata-determinism)
    static cata_default_random_engine eng(
        std::chrono::high_resolution_clock::now().time_since_epoch().count() );
    return eng;
}

void Random::set_seed( unsigned int seed )
{
    if( seed != 0 ) {
        engine().seed( seed );
    }
}

void Random::reset_history()
{
    hash = initial_hash;
    count = 0;
}

uint64_t Random::history_hash()
{
    return hash;
}

uint64_t Random::history_count()
{
    return count;
}

void Random::set_trace( bool trace )
{
    tracing = trace;
}

void Random::record( const char *kind, double a, double b, double result )
{
    const auto mix = []( uint64_t value ) {
        hash = ( hash ^ value ) * 1099511628211ULL;
        hash ^= hash >> 32;
    };
    for( const char *c = kind; *c != '\0'; ++c ) {
        mix( static_cast<unsigned char>( *c ) );
    }
    for( const double value : {
             a, b, result
         } ) {
        uint64_t bits = 0;
        std::memcpy( &bits, &value, sizeof( bits ) );
        mix( bits );
    }
    ++count;
    if( tracing ) {
        const std::streamsize precision = std::cout.precision( 17 );
        std::cout << "RNG|" << count << "|" << kind << "|" << a << "|" << b << "|" << result << std::endl;
        std::cout.precision( precision );
    }
}

unsigned int Random::bits()
{
    const unsigned int result = portable_mode ? portable_rng::uint_bits( engine() ) :
           platform_rng::uint_bits( engine() );
    record( "bits", 0, 0, result );
    return result;
}

int Random::uniform_int( int lo, int hi )
{
    const int result = portable_mode ? portable_rng::uniform_int( engine(), lo, hi ) :
           platform_rng::uniform_int( engine(), lo, hi );
    record( "int", lo, hi, result );
    return result;
}

double Random::uniform_real( double lo, double hi )
{
    const double result = portable_mode ? portable_rng::uniform_real( engine(), lo, hi ) :
           platform_rng::uniform_real( engine(), lo, hi );
    record( "real", lo, hi, result );
    return result;
}

double Random::normal( double mean, double stddev )
{
    const double result = portable_mode ? portable_rng::normal( engine(), mean, stddev ) :
           platform_rng::normal( engine(), mean, stddev );
    record( "normal", mean, stddev, result );
    return result;
}

double Random::exponential( double lambda )
{
    const double result = portable_mode ? portable_rng::exponential( engine(), lambda ) :
           platform_rng::exponential( engine(), lambda );
    record( "exponential", lambda, 0, result );
    return result;
}

double Random::chi_squared( double trial_num )
{
    const double result = portable_mode ? portable_rng::chi_squared( engine(), trial_num ) :
           platform_rng::chi_squared( engine(), trial_num );
    record( "chi_squared", trial_num, 0, result );
    return result;
}

int Random::poisson( double mean )
{
    const int result = portable_mode ? portable_rng::poisson( engine(), mean ) :
           platform_rng::poisson( engine(), mean );
    record( "poisson", mean, 0, result );
    return result;
}

int Random::binomial( int trials, double probability )
{
    const int result = portable_mode ? portable_rng::binomial( engine(), trials, probability ) :
           platform_rng::binomial( engine(), trials, probability );
    record( "binomial", trials, probability, result );
    return result;
}

int Random::discrete( const std::vector<double> &weights )
{
    const int result = portable_mode ? portable_rng::discrete( engine(), weights ) :
           platform_rng::discrete( engine(), weights );
    for( const double weight : weights ) {
        record( "weight", 0, 0, weight );
    }
    record( "discrete", static_cast<double>( weights.size() ), 0, result );
    return result;
}

void Random::set_portable_mode( bool portable )
{
    portable_mode = portable;
}

uint64_t Random::seeded_uint64( unsigned int seed, uint64_t lo, uint64_t hi )
{
    const uint64_t result = portable_mode ? portable_rng::seeded_uint64( seed, lo, hi ) :
           platform_rng::seeded_uint64( seed, lo, hi );
    record( "seeded", seed, static_cast<double>( hi ), static_cast<double>( result ) );
    return result;
}

std::vector<int> Random::sequence( std::size_t count, int lo, int hi, int seed )
{
    std::vector<int> result;
    result.reserve( count );

    // NOLINTNEXTLINE(cata-determinism)
    cata_default_random_engine eng( seed );
    for( std::size_t i = 0; i < count; i++ ) {
        result.push_back( portable_mode ? portable_rng::uniform_int( eng, lo, hi ) :
                          platform_rng::uniform_int( eng, lo, hi ) );
    }
    for( const int value : result ) {
        record( "sequence", seed, hi, value );
    }
    return result;
}
