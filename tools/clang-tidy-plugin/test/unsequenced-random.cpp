// RUN: %check_clang_tidy -allow-stdinc %s cata-unsequenced-random %t -- --load=%cata_plugin -- -isystem %cata_include -isystem %cata_third_party_include

#include "rng.h"

void g( int, int );
int h( int );

struct B {
    B( int, int );
    void set( int, int );
};

struct C {
    C operator+( const C & ) const;
    C &operator<<( int );
    void operator()( int, int ) const;
};

C make( int );

void f0()
{
    g( rng( 0, 1 ), rng( 0, 1 ) );
    // CHECK-MESSAGES: [[@LINE-1]]:5: warning: Random calls in operands that are evaluated in an unspecified order.  Draw each value into a local variable first. [cata-unsequenced-random]
    g( h( rng( 0, 1 ) ), one_in( 2 ) );
    // CHECK-MESSAGES: [[@LINE-1]]:5: warning: Random calls in operands
    int a = rng( 0, 1 ) - rng( 0, 1 );
    // CHECK-MESSAGES: [[@LINE-1]]:13: warning: Random calls in operands
    B b( dice( 1, 6 ), dice( 1, 6 ) );
    // CHECK-MESSAGES: [[@LINE-1]]:7: warning: Random calls in operands
    b.set( rng( 0, 1 ), x_in_y( 1, 2 ) );
    // CHECK-MESSAGES: [[@LINE-1]]:5: warning: Random calls in operands
    make( rng( 0, 1 ) ) + make( rng( 0, 1 ) );
    // CHECK-MESSAGES: [[@LINE-1]]:5: warning: Random calls in operands
    C c;
    c( rng( 0, 1 ), rng( 0, 1 ) );
    // CHECK-MESSAGES: [[@LINE-1]]:5: warning: Random calls in operands
}

void f1()
{
    g( rng( 0, 1 ), 1 );
    bool a = one_in( 2 ) && one_in( 3 );
    bool b = one_in( 2 ) || one_in( 3 );
    int c = one_in( 2 ) ? rng( 0, 1 ) : rng( 2, 3 );
    B d{ rng( 0, 1 ), rng( 0, 1 ) };
    int e[] = { rng( 0, 1 ), rng( 0, 1 ) };
    rng( 0, rng( 0, 1 ) );
    int f = rng( 0, 1 );
    f += rng( 0, 1 );
    e[rng( 0, 1 )] = rng( 0, 1 );
    make( rng( 0, 1 ) ) << rng( 0, 1 );
    g( rng_seeded_uint64( 1, 0, 1 ), rng_seeded_uint64( 2, 0, 1 ) );
}
