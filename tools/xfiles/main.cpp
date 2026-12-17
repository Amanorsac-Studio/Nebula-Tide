// NebulaXFilesTest <loops folder>: with NEBULA_X_LOOP_FILES, every loop must be
// found where the app looks for it, and be exactly the one in that folder.
#include <juce_core/juce_core.h>
#include "XLoopData.h"
#include <iostream>

int main (int argc, char** argv)
{
    const juce::File wanted (juce::File::getCurrentWorkingDirectory().getChildFile (juce::String::fromUTF8 (argc > 1 ? argv[1] : "loops")));
    int wrong = 0;
    for (int again = 0; again < 2; ++again)
        for (int i = 0; i < XLoopData::namedResourceListSize; ++i)
        {
            int size = 0;
            const auto* d = XLoopData::getNamedResource (XLoopData::namedResourceList[i], size);
            juce::MemoryBlock real;
            wanted.getChildFile (juce::String::fromUTF8 (XLoopData::originalFilenames[i])).loadFileAsData (real);
            if (d == nullptr || size == 0 || (size_t) size != real.getSize() || ! real.matches (d, (size_t) size))
                { ++wrong; std::cout << "  FAIL  " << XLoopData::originalFilenames[i] << std::endl; }
        }
    std::cout << XLoopData::namedResourceListSize << " files, " << (wrong == 0 ? "ALL PASSED" : "FAILED") << std::endl;
    return wrong == 0 ? 0 : 1;
}
