#include <app/server_e2e/process.hpp>
#include <cerrno>
#include <cstdio>
#include <stdexcept>
#include <string>
#include <system_error>

namespace turner::app_server_e2e
{

std::string process::read_line () const
{
	std::string line;
	while (true)
	{
		const auto c = std::getc(output_.get());
		if (c == '\n')
		{
			return line;
		}
		if (c == EOF)
		{
			if (std::ferror(output_.get()) != 0)
			{
				throw std::system_error(errno, std::generic_category(), "getc");
			}
			throw std::runtime_error("child process closed its output");
		}
		line += static_cast<char>(c);
	}
}

void process::close_input () noexcept
{
	input_.reset();
}

} // namespace turner::app_server_e2e
