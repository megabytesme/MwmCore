#include "coding/files_container.hpp"

#include <exception>
#include <iostream>
#include <string>

int main(int argc, char ** argv)
{
  if (argc != 2)
  {
    std::cerr << "Usage: mwmcore_inspect <path-to-mwm>\n";
    return 2;
  }

  try
  {
    FilesContainerR container(argv[1]);

    std::cout << "file: " << container.GetFileName() << "\n";
    std::cout << "size: " << container.GetFileSize() << "\n";
    std::cout << "sections:\n";

    container.ForEachTagInfo([](FilesContainerBase::TagInfo const & info)
    {
      std::cout << "  " << info.m_tag << " offset=" << info.m_offset << " size=" << info.m_size << "\n";
    });

    return 0;
  }
  catch (std::exception const & ex)
  {
    std::cerr << "mwmcore_inspect failed: " << ex.what() << "\n";
    return 1;
  }
}
