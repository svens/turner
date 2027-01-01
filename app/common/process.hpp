#pragma once

/**
 * \file app/common/process.hpp
 * Processes
 */

#include <cstddef>

/// The calling process
namespace turner::app_common::this_process
{

/// Raise soft limit of open descriptors to \a count if it is lower, but not above the hard limit.
/// No effect on Windows, which has no such limit.
void raise_descriptor_limit (std::size_t count) noexcept;

} // namespace turner::app_common::this_process
