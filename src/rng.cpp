#include "rng.h"

#include <algorithm>
#include <chrono>
#include <cmath>

#include "calendar.h"
#include "cata_assert.h"
#include "cata_utility.h"
#include "debug.h"
#include "units.h"

namespace
{

bool portable_mode = false;

// Random values from the standard library distributions.
// The algorithms behind them are chosen by each standard library implementation,
// so results for the same seed differ between platforms.
class platform_rng
{
    public:
        static unsigned int uint_bits( cata_default_random_engine &eng ) {
            // Whole uint range.
            static std::uniform_int_distribution<unsigned int> dist;
            return dist( eng );
        }

        static int uniform_int( cata_default_random_engine &eng, int lo, int hi ) {
            static std::uniform_int_distribution<int> dist;
            return dist( eng, std::uniform_int_distribution<>::param_type( lo, hi ) );
        }

        static double uniform_real( cata_default_random_engine &eng, double lo, double hi ) {
            static std::uniform_real_distribution<double> dist;
            return dist( eng, std::uniform_real_distribution<>::param_type( lo, hi ) );
        }

        static double normal( cata_default_random_engine &eng, double mean, double stddev ) {
            static std::normal_distribution<double> dist;
            // Clear cached state -- some implementations (Box-Muller) generate pairs
            // and cache the spare, which survives engine re-seeding.
            dist.reset();
            return dist( eng, std::normal_distribution<>::param_type( mean, stddev ) );
        }

        static double exponential( cata_default_random_engine &eng, double lambda ) {
            static std::exponential_distribution<double> dist;
            dist.reset();
            return dist( eng, std::exponential_distribution<>::param_type( lambda ) );
        }

        static double chi_squared( cata_default_random_engine &eng, double trial_num ) {
            static std::chi_squared_distribution<double> dist;
            // chi_squared internally uses gamma_distribution which may cache state.
            dist.reset();
            return dist( eng, std::chi_squared_distribution<>::param_type( trial_num ) );
        }

        static int poisson( cata_default_random_engine &eng, double mean ) {
            std::poisson_distribution<int> dist( mean );
            return dist( eng );
        }

        static int binomial( cata_default_random_engine &eng, int trials, double probability ) {
            std::binomial_distribution<int> dist( trials, probability );
            return dist( eng );
        }

        static int discrete( cata_default_random_engine &eng, const std::vector<double> &weights ) {
            std::discrete_distribution<int> dist( weights.begin(), weights.end() );
            return dist( eng );
        }

        static uint64_t seeded_uint64( unsigned int seed, uint64_t lo, uint64_t hi ) {
            // uniform_int_distribution always returns zero when the random engine is
            // cata_default_random_engine aka std::minstd_rand0 and the seed is small,
            // so std::mt19937 is used instead. This engine is deterministically seeded,
            // so acceptable.
            // NOLINTNEXTLINE(cata-determinism)
            std::mt19937 generator( seed );
            std::uniform_int_distribution<uint64_t> dist( lo, hi );
            return dist( generator );
        }
};

// Random values from Cataclysm's own distribution algorithms.
// They only use the raw engine output, which the C++ standard defines exactly,
// and plain arithmetic, so the same seed gives the same results on every platform.
// The only exception is the last bit of std::log, std::exp and std::cos, which the
// standard doesn't pin down; that only affects the floating point distributions.
class portable_rng
{
    public:
        static unsigned int uint_bits( cata_default_random_engine &eng ) {
            return static_cast<unsigned int>( below( eng, uint64_t( 1 ) << 32 ) );
        }

        static int uniform_int( cata_default_random_engine &eng, int lo, int hi ) {
            const uint64_t span = static_cast<uint64_t>( static_cast<int64_t>( hi ) - lo ) + 1;
            return static_cast<int>( lo + static_cast<int64_t>( below( eng, span ) ) );
        }

        static double uniform_real( cata_default_random_engine &eng, double lo, double hi ) {
            return lo + unit_interval( eng ) * ( hi - lo );
        }

        // Box-Muller transform. Only one of the two values is used, so there is
        // no cached state that would survive re-seeding the engine.
        static double normal( cata_default_random_engine &eng, double mean, double stddev ) {
            const double u1 = 1.0 - unit_interval( eng );
            const double u2 = unit_interval( eng );
            const double z = std::sqrt( -2.0 * std::log( u1 ) ) * std::cos( two_pi * u2 );
            return mean + stddev * z;
        }

        static double exponential( cata_default_random_engine &eng, double lambda ) {
            return -std::log( 1.0 - unit_interval( eng ) ) / lambda;
        }

        // A chi-squared distribution with k degrees of freedom is a gamma
        // distribution with shape k / 2 and scale 2.
        static double chi_squared( cata_default_random_engine &eng, double trial_num ) {
            return 2.0 * gamma( eng, trial_num / 2.0 );
        }

        static int poisson( cata_default_random_engine &eng, double mean ) {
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

        // Counts successes by skipping over the failures between them, which
        // follow a geometric distribution. Takes about trials * min(p, 1 - p) steps.
        static int binomial( cata_default_random_engine &eng, int trials, double probability ) {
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

        static int discrete( cata_default_random_engine &eng, const std::vector<double> &weights ) {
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
            for( size_t i = 0; i < weights.size(); ++i ) {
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

        static uint64_t seeded_uint64( unsigned int seed, uint64_t lo, uint64_t hi ) {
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

    private:
        static constexpr double two_pi = 6.283185307179586476925286766559;
        static constexpr uint64_t engine_span = cata_default_random_engine::max() -
                                                cata_default_random_engine::min() + 1;
        static constexpr uint64_t engine_span_squared = engine_span * engine_span;

        // One raw engine value, shifted to [0, engine_span).
        static uint64_t raw( cata_default_random_engine &eng ) {
            return eng() - cata_default_random_engine::min();
        }

        // A uniform integer in [0, bound), for 0 < bound <= engine_span_squared.
        // Values that would make some results more likely are drawn again.
        static uint64_t below( cata_default_random_engine &eng, uint64_t bound ) {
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

        // A uniform double in [0, 1).
        static double unit_interval( cata_default_random_engine &eng ) {
            double value;
            do {
                uint64_t bits = raw( eng ) * engine_span;
                bits += raw( eng );
                value = static_cast<double>( bits ) / static_cast<double>( engine_span_squared );
            } while( value >= 1.0 );
            return value;
        }

        // Marsaglia and Tsang's method, with the usual boost for shapes below 1.
        static double gamma( cata_default_random_engine &eng, double shape ) {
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
};

} // namespace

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

unsigned int Random::bits()
{
    return portable_mode ? portable_rng::uint_bits( engine() ) :
           platform_rng::uint_bits( engine() );
}

int Random::uniform_int( int lo, int hi )
{
    return portable_mode ? portable_rng::uniform_int( engine(), lo, hi ) :
           platform_rng::uniform_int( engine(), lo, hi );
}

double Random::uniform_real( double lo, double hi )
{
    return portable_mode ? portable_rng::uniform_real( engine(), lo, hi ) :
           platform_rng::uniform_real( engine(), lo, hi );
}

double Random::normal( double mean, double stddev )
{
    return portable_mode ? portable_rng::normal( engine(), mean, stddev ) :
           platform_rng::normal( engine(), mean, stddev );
}

double Random::exponential( double lambda )
{
    return portable_mode ? portable_rng::exponential( engine(), lambda ) :
           platform_rng::exponential( engine(), lambda );
}

double Random::chi_squared( double trial_num )
{
    return portable_mode ? portable_rng::chi_squared( engine(), trial_num ) :
           platform_rng::chi_squared( engine(), trial_num );
}

int Random::poisson( double mean )
{
    return portable_mode ? portable_rng::poisson( engine(), mean ) :
           platform_rng::poisson( engine(), mean );
}

int Random::binomial( int trials, double probability )
{
    return portable_mode ? portable_rng::binomial( engine(), trials, probability ) :
           platform_rng::binomial( engine(), trials, probability );
}

int Random::discrete( const std::vector<double> &weights )
{
    return portable_mode ? portable_rng::discrete( engine(), weights ) :
           platform_rng::discrete( engine(), weights );
}

void Random::set_portable_mode( bool portable )
{
    portable_mode = portable;
}

bool Random::is_portable_mode()
{
    return portable_mode;
}

unsigned int rng_bits()
{
    return Random::bits();
}

int rng( int lo, int hi )
{
    if( lo > hi ) {
        std::swap( lo, hi );
    }
    return Random::uniform_int( lo, hi );
}

double rng_float( double lo, double hi )
{
    if( lo > hi ) {
        std::swap( lo, hi );
    }
    if( std::isfinite( lo ) && std::isfinite( hi ) ) {
        return Random::uniform_real( lo, hi );
    }
    debugmsg( "rng_float called with nan/inf" );
    return 0;
}

int rng_poisson( double mean )
{
    return Random::poisson( mean );
}

int rng_binomial( int trials, double probability )
{
    return Random::binomial( trials, probability );
}

int rng_discrete( const std::vector<double> &weights )
{
    return Random::discrete( weights );
}

uint64_t rng_seeded_uint64( unsigned int seed, uint64_t lo, uint64_t hi )
{
    if( lo > hi ) {
        std::swap( lo, hi );
    }
    return portable_mode ? portable_rng::seeded_uint64( seed, lo, hi ) :
           platform_rng::seeded_uint64( seed, lo, hi );
}

units::angle random_direction()
{
    return rng_float( 0_pi_radians, 2_pi_radians );
}

// Returns the area under a curve with provided standard deviation and center
// from difficulty to positive infinity. That is, the chance that a normal roll on
// said curve will return a value of difficulty or greater.
float normal_roll_chance( float center, float stddev, float difficulty )
{
    cata_assert( stddev >= 0.f );
    // We're going to be using them a lot, so let's name our variables.
    // M = the given "center" of the curve
    // S = the given standard deviation of the curve
    // A = the difficulty
    // So, the equation of the normal curve is...
    // y = (1.f/(S*std::sqrt(2 * M_PI))) * exp(-(std::pow(x - M, 2))/(2 * std::pow(S, 2)))
    // Thanks to wolfram alpha, we know the integral of that from A to B to be
    // 0.5 * (erf((M-A)/(std::sqrt(2) * S)) - erf((M-B)/(std::sqrt(2) * S)))
    // And since we know B to be infinity, we can simplify that to
    // 0.5 * (erfc((A-m)/(std::sqrt(2)* S))+sgn(S)-1) (as long as S != 0)
    // Wait a second, what are erf, erfc and sgn?
    // Oh, those are the error function, complementary error function, and sign function
    // Luckily, erf() is provided to us in math.h, and erfc is just 1 - erf
    // Sign is pretty obvious x > 0 ? x == 0 ? 0 : 1 : -1;
    // Since we know S will always be > 0, that term vanishes.

    // With no standard deviation, we will always return center
    if( stddev == 0.f ) {
        return ( center > difficulty ) ? 1.f : 0.f;
    }

    float numerator = difficulty - center;
    float denominator = std::sqrt( 2 ) * stddev;
    float compl_erf = 1.f - std::erf( numerator / denominator );
    return 0.5 * compl_erf;
}

double normal_roll( double mean, double stddev )
{
    return Random::normal( mean, stddev );
}

double exponential_roll( double lambda )
{
    return Random::exponential( lambda );
}

double chi_squared_roll( double trial_num )
{
    return Random::chi_squared( trial_num );
}

double rng_exponential( double min, double mean )
{
    const double adjusted_mean = mean - min;
    if( adjusted_mean <= 0.0 ) {
        return 0.0;
    }
    // lambda = 1 / mean
    return min + exponential_roll( 1.0 / adjusted_mean );
}

bool one_in( int chance )
{
    return chance <= 1 || rng( 0, chance - 1 ) == 0;
}

bool one_turn_in( const time_duration &duration )
{
    return one_in( to_turns<int>( duration ) );
}

bool x_in_y( double x, double y )
{
    return rng_float( 0.0, 1.0 ) <= x / y;
}

int dice( int number, int sides )
{
    int ret = 0;
    for( int i = 0; i < number; i++ ) {
        ret += rng( 1, sides );
    }
    return ret;
}

// probabilistically round a double to an int
// 1.3 has a 70% chance of rounding to 1, 30% chance to 2.
int roll_remainder( double value )
{
    double integ;
    double frac = modf( value, &integ );
    if( value > 0.0 && value > integ && x_in_y( frac, 1.0 ) ) {
        integ++;
    } else if( value < 0.0 && value < integ && x_in_y( -frac, 1.0 ) ) {
        integ--;
    }

    return integ;
}

// http://www.cse.yorku.ca/~oz/hash.html
// for world seeding.
int djb2_hash( const unsigned char *input )
{
    unsigned int hash = 5381;
    unsigned char c = *input++;
    while( c != '\0' ) {
        hash = ( ( hash << 5 ) + hash ) + c; /* hash * 33 + c */
        c = *input++;
    }
    return hash;
}

std::vector<int> rng_sequence( size_t count, int lo, int hi, int seed )
{
    if( lo > hi ) {
        std::swap( lo, hi );
    }
    std::vector<int> result;
    result.reserve( count );

    // NOLINTNEXTLINE(cata-determinism)
    cata_default_random_engine eng( seed );
    for( size_t i = 0; i < count; i++ ) {
        result.push_back( portable_mode ? portable_rng::uniform_int( eng, lo, hi ) :
                          platform_rng::uniform_int( eng, lo, hi ) );
    }
    return result;
}

double rng_normal( double lo, double hi )
{
    if( lo > hi ) {
        std::swap( lo, hi );
    }

    const double range = ( hi - lo ) / 4;
    if( range == 0.0 ) {
        return hi;
    }
    double val = normal_roll( ( hi + lo ) / 2, range );
    return clamp( val, lo, hi );
}

void rng_set_engine_seed( unsigned int seed )
{
    Random::set_seed( seed );
}

std::string random_string( size_t length )
{
    auto randchar = []() -> char {
        // NOLINTNEXTLINE(modernize-avoid-c-arrays)
        static constexpr char charset[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
        "abcdefghijklmnopqrstuvwxyz";
        static constexpr size_t num_chars = sizeof( charset ) - 1;
        return charset[rng( 0, num_chars - 1 )];
    };
    std::string str( length, 0 );
    std::generate_n( str.begin(), length, randchar );
    return str;
}
