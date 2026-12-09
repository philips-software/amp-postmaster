#include "postmaster/programmer/TargetFlash.hpp"
#include "services/st_util/test_doubles/StBootloaderCommunicatorMock.hpp"
#include "gmock/gmock.h"

class TargetFlashTest
    : public testing::Test
{
public:
    testing::StrictMock<services::StBootloaderCommunicatorMock> communicator;
    application::TargetFlash targetFlash;
};

TEST_F(TargetFlashTest, stm32f76x_has_12_sectors_of_2_MB_in_total)
{
    auto flash = targetFlash.Create(0x451, communicator);

    ASSERT_NE(nullptr, flash);
    EXPECT_EQ(12, flash->NumberOfSectors());
    EXPECT_EQ(2 * 1024 * 1024, flash->TotalSize());
}

TEST_F(TargetFlashTest, stm32wb5x_has_256_pages_of_4_kB)
{
    auto flash = targetFlash.Create(0x495, communicator);

    ASSERT_NE(nullptr, flash);
    EXPECT_EQ(256, flash->NumberOfSectors());
    EXPECT_EQ(4096, flash->SizeOfSector(0));
}

TEST_F(TargetFlashTest, unknown_target_is_not_supported)
{
    EXPECT_EQ(nullptr, targetFlash.Create(0x123, communicator));
}
