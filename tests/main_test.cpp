#include <gtest/gtest.h>
#include "core/AppContext.h"
#include "logging/Logger.h"

TEST(AppContext, ReportsVersion) {
    EXPECT_EQ(adl::core::AppContext::Instance().GetVersion(), "1.0.0");
}

TEST(Logger, InitIsIdempotent) {
    adl::logging::InitLogger();
    EXPECT_NO_THROW(adl::logging::InitLogger());
    EXPECT_NE(adl::logging::GetLogger(), nullptr);
}