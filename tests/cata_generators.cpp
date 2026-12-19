#include "cata_generators.h"

#include <memory>

#include "point.h"
#include "rng.h"

namespace
{

class RandomPointGenerator final :
    public Catch::Generators::IGenerator<point>
{
    public:
        RandomPointGenerator( int low, int high ) :
            low( low ),
            high( high ) {
            this->next();
        }

        const point &get() const override {
            return current_point;
        }

        bool next() override {
            const int x = rng( low, high );
            const int y = rng( low, high );
            current_point = point( x, y );
            return true;
        }
    protected:
        int low;
        int high;
        point current_point;
};

class RandomTripointGenerator final :
    public Catch::Generators::IGenerator<tripoint>
{
    public:
        RandomTripointGenerator( int low, int high, int zlow, int zhigh ) :
            low( low ),
            high( high ),
            zlow( zlow ),
            zhigh( zhigh ) {
            this->next();
        }

        const tripoint &get() const override {
            return current_point;
        }

        bool next() override {
            const int x = rng( low, high );
            const int y = rng( low, high );
            const int z = rng( zlow, zhigh );
            current_point = tripoint( x, y, z );
            return true;
        }
    protected:
        int low;
        int high;
        int zlow;
        int zhigh;
        tripoint current_point;
};

} // namespace

Catch::Generators::GeneratorWrapper<point> random_points( int low, int high )
{
    return Catch::Generators::GeneratorWrapper<point>(
               std::make_unique<RandomPointGenerator>( low, high ) );
}

Catch::Generators::GeneratorWrapper<tripoint> random_tripoints(
    int low, int high, int zlow, int zhigh )
{
    return Catch::Generators::GeneratorWrapper<tripoint>(
               std::make_unique<RandomTripointGenerator>( low, high, zlow, zhigh ) );
}
