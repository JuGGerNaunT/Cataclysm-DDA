#include <cmath>
#include <cstddef>
#include <functional>
#include <optional>
#include <ostream>
#include <random>
#include <vector>

#include "cata_catch.h"
#include "cata_scope_helpers.h"
#include "rng.h"
#include "test_statistics.h"

static void check_remainder( float proportion )
{
    statistics<float> stats;
    const epsilon_threshold target_range{ proportion, 0.05 };
    do {
        stats.add( roll_remainder( proportion ) );
    } while( stats.n() < 200 || stats.uncertain_about( target_range ) );
    INFO( "Goal: " << proportion );
    INFO( "Result: " << stats.avg() );
    INFO( "Samples: " << stats.n() );
    CHECK( stats.test_threshold( target_range ) );
}

TEST_CASE( "roll_remainder_distribution", "[rng]" )
{
    check_remainder( 0.0 );
    check_remainder( 0.01 );
    check_remainder( -0.01 );
    check_remainder( 1.5 );
    check_remainder( -1.5 );
    check_remainder( 1.75 );
    check_remainder( -1.75 );
    check_remainder( 1.1 );
    check_remainder( -1.1 );
    check_remainder( 1.0 );
    check_remainder( -1.0 );
    check_remainder( 10.0 );
    check_remainder( -10.0 );
    check_remainder( 10.5 );
    check_remainder( -10.5 );
}

static void check_x_in_y( double x, double y )
{
    statistics<bool> stats( Z99_999_9 );
    const epsilon_threshold target_range{ x / y, 0.05 };
    do {
        stats.add( x_in_y( x, y ) );
    } while( stats.n() < 500 || stats.uncertain_about( target_range ) );
    INFO( "Goal: " << x << " / " << y << " ( " << x / y << " )" );
    INFO( "Result: " << stats.avg() );
    INFO( "Samples: " << stats.n() );
    CHECK( stats.test_threshold( target_range ) );
}

TEST_CASE( "x_in_y_distribution", "[rng]" )
{
    float y_increment = 0.01f;
    // NOLINTNEXTLINE(clang-analyzer-security.FloatLoopCounter,cert-flp30-c,bugprone-float-loop-counter)
    for( float y = 0.1f; y < 500.0f; y += y_increment ) {
        y_increment *= 1.1f;
        float x_increment = 0.1f;
        // NOLINTNEXTLINE(clang-analyzer-security.FloatLoopCounter,cert-flp30-c,bugprone-float-loop-counter)
        for( float x = 0.1f; x < y; x += x_increment ) {
            check_x_in_y( x, y );
            x_increment *= 1.1f;
        }
    }
}

TEST_CASE( "random_entry_preserves_constness", "[rng]" )
{
    const std::vector<int> v0{ 4321 };
    int i0 = *random_entry_opt( v0 );
    CHECK( i0 == 4321 );

    std::vector<int> v1{ 1234 };
    int &i1 = *random_entry_opt( v1 );
    CHECK( i1 == 1234 );
    i1 = 5678;
    CHECK( v1[0] == 5678 );
}

TEST_CASE( "platform_rng_matches_the_standard_library", "[rng]" )
{
    on_out_of_scope restore_mode( []() {
        rng_set_portable_mode( true );
    } );
    rng_set_portable_mode( false );
    rng_set_engine_seed( 12345 );
    // NOLINTNEXTLINE(cata-determinism,bugprone-random-generator-seed,cert-msc32-c,cert-msc51-cpp)
    cata_default_random_engine expected_engine( 12345 );
    std::uniform_int_distribution<int> expected_dist( 0, 99 );
    for( int i = 0; i < 10; ++i ) {
        CHECK( rng( 0, 99 ) == expected_dist( expected_engine ) );
    }
}

TEST_CASE( "portable_rng_gives_the_same_values_on_every_platform", "[rng]" )
{
    REQUIRE( rng_is_portable_mode() );
    rng_set_engine_seed( 12345 );

    std::vector<int> ints;
    ints.reserve( 22 );
    for( int i = 0; i < 5; ++i ) {
        ints.push_back( rng( 0, 99 ) );
    }
    ints.push_back( rng( -1000000, 1000000 ) );
    ints.push_back( static_cast<int>( rng_bits() % 1000000 ) );
    std::vector<int> deck{ 0, 1, 2, 3, 4, 5, 6, 7, 8, 9 };
    rng_shuffle( deck.begin(), deck.end() );
    ints.insert( ints.end(), deck.begin(), deck.end() );
    ints.push_back( rng_discrete( { 1, 2, 3, 4 } ) );
    ints.push_back( rng_poisson( 3 ) );
    ints.push_back( rng_poisson( 50 ) );
    ints.push_back( rng_binomial( 20, 0.3 ) );
    ints.push_back( static_cast<int>( rng_seeded_uint64( 42, 0, 1000 ) ) );
    const std::vector<int> expected_ints{
        14, 23, 15, 95, 30, 854944, 579859, 4, 3, 6, 7, 2, 1, 0, 8, 5, 9, 0, 3, 53, 5, 482
    };
    CHECK( ints == expected_ints );

    const std::vector<double> doubles{
        rng_float( 0.0, 1.0 ), normal_roll( 0.0, 1.0 ), exponential_roll( 1.0 ), chi_squared_roll( 3.0 )
    };
    const std::vector<double> expected_doubles{
        0.1777828765811264, -0.21567088418352745, 0.69075556805344873, 1.9049526553305267
    };
    REQUIRE( doubles.size() == expected_doubles.size() );
    for( size_t i = 0; i < doubles.size(); ++i ) {
        // The last bits of std::log and std::cos may differ between platforms.
        CHECK( doubles[i] == Approx( expected_doubles[i] ).epsilon( 1e-9 ) );
    }
}

template<typename F>
static void check_mean_and_variance( F roll, double mean, double variance )
{
    const int samples = 200000;
    double sum = 0.0;
    double sum_squares = 0.0;
    for( int i = 0; i < samples; ++i ) {
        const double value = roll();
        sum += value;
        sum_squares += value * value;
    }
    const double sample_mean = sum / samples;
    const double sample_variance = sum_squares / samples - sample_mean * sample_mean;
    INFO( "Expected mean " << mean << ", got " << sample_mean );
    CHECK( std::abs( sample_mean - mean ) < 5.0 * std::sqrt( variance / samples ) );
    INFO( "Expected variance " << variance << ", got " << sample_variance );
    CHECK( std::abs( sample_variance - variance ) < 0.1 * variance );
}

TEST_CASE( "portable_rng_distributions_have_the_expected_shape", "[rng]" )
{
    REQUIRE( rng_is_portable_mode() );
    check_mean_and_variance( []() {
        return rng( 0, 9 );
    }, 4.5, 8.25 );
    check_mean_and_variance( []() {
        return rng_float( 0.0, 1.0 );
    }, 0.5, 1.0 / 12.0 );
    check_mean_and_variance( []() {
        return normal_roll( 5.0, 2.0 );
    }, 5.0, 4.0 );
    check_mean_and_variance( []() {
        return exponential_roll( 0.5 );
    }, 2.0, 4.0 );
    check_mean_and_variance( []() {
        return chi_squared_roll( 3.0 );
    }, 3.0, 6.0 );
    check_mean_and_variance( []() {
        return chi_squared_roll( 0.5 );
    }, 0.5, 1.0 );
    check_mean_and_variance( []() {
        return rng_poisson( 3.0 );
    }, 3.0, 3.0 );
    check_mean_and_variance( []() {
        return rng_poisson( 50.0 );
    }, 50.0, 50.0 );
    check_mean_and_variance( []() {
        return rng_binomial( 20, 0.3 );
    }, 6.0, 4.2 );
    check_mean_and_variance( []() {
        return rng_binomial( 50, 0.8 );
    }, 40.0, 8.0 );
    check_mean_and_variance( []() {
        return rng_discrete( { 1, 3 } );
    }, 0.75, 0.1875 );
}

TEST_CASE( "portable_rng_handles_extreme_parameters", "[rng]" )
{
    REQUIRE( rng_is_portable_mode() );
    CHECK( rng_binomial( 100, 1e-300 ) == 0 );
    CHECK( rng_binomial( 100, 1.0 - 1e-300 ) == 100 );
    CHECK( rng_binomial( 100, std::nan( "" ) ) == 0 );
    CHECK( rng_poisson( std::nan( "" ) ) == 0 );
    CHECK( rng_poisson( -5.0 ) == 0 );
}
