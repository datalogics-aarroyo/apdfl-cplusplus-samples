// Copyright (c) 2026, Datalogics, Inc. All rights reserved.
//
//
// This sample demonstrates the TagProcessor plugin, which tags a PDF document
// for accessibility. The plugin finds the layout of each page with local
// machine-learning models, and adds a structure tree that marks the headings,
// paragraphs, lists, tables and figures in reading order.
//
// By default the sample tags constitution.pdf from the samples' input directory
// and writes the result to AutotagDocument-out.pdf in the current working
// directory. It also writes the confidence report of the run to
// AutotagDocument-report.json.
//
// Command-line:  <input-file> <output-file>     (Optional)
//

#include <cstring>
#include <iostream>
#include <string>

#include "InitializeLibrary.h"
#include "APDFLDoc.h"

#include "ASExtraCalls.h"

// The APDFL headers above already define ASBool, ASInt32 and the other base
// types, so TagProcessorExpT.h must not define its own.
#define TAGPROCESSOR_APDFL_HOST
#include "TagProcessorCalls.h"

// TagProcessorCalls.h declares gTagProcessorHFT as extern; the client
// application must provide the actual definition. The call macros dereference
// it to call through the Host Function Table obtained from APDFL's extension
// manager.
void *gTagProcessorHFT = NULL;

#define DIR_LOC "../../../../Resources/Sample_Input/"
#define DEF_INPUT "constitution.pdf"
#define DEF_OUTPUT "AutotagDocument-out.pdf"
#define DEF_REPORT "AutotagDocument-report.json"

// The layout and table-structure models ship in the Resources/models directory
// of the installation.
#define MODELS_DIR "../../../../Resources/models"

static const char *GradeName(TagProcessorGrade grade) {
    switch (grade) {
    case kTagProcessorGradePoor:      return "poor";
    case kTagProcessorGradeFair:      return "fair";
    case kTagProcessorGradeGood:      return "good";
    case kTagProcessorGradeExcellent: return "excellent";
    default:                          return "none (no evidence for a grade)";
    }
}

static const char *LimitingFactorName(TagProcessorLimitingFactor factor) {
    switch (factor) {
    case kTagProcessorLimitNone:           return "nothing";
    case kTagProcessorLimitNoTextLayer:    return "a page with no text layer (run OCR first)";
    case kTagProcessorLimitCoverage:       return "little of the document backed by a layout detection";
    case kTagProcessorLimitDetection:      return "low layout-model confidence in its labels";
    case kTagProcessorLimitTableStructure: return "weak table structure";
    default:                               return "not stated";
    }
}

int main(int argc, char **argv) {
    APDFLib lib;             // Initialize the Adobe PDF Library.
    ASErrorCode errCode = 0; // Variable used to report any exceptions/errors if they occurred.

    if (lib.isValid() == false) // If there was a problem in initialization, return the error code.
        return lib.getInitError();

    std::string csInputFileName(argc > 1 ? argv[1] : DIR_LOC DEF_INPUT);
    std::string csOutputFileName(argc > 2 ? argv[2] : DEF_OUTPUT);

    DURING

        //=========================================================================================================================
        // 1) Locate the TagProcessor plugin in the APDFL extension manager and initialize it.
        //=========================================================================================================================

        // APDFL loads DL210TagProcessor.ppi from the Binaries directory. If no
        // plugin answers to the name, the lookup raises an error.
        gTagProcessorHFT = InitTagProcessorHFT;
        if (gTagProcessorHFT == NULL) {
            std::cout << "Could not locate the TagProcessor plugin. Ensure the "
                         "plugin binary is present in the APDFL Binaries directory."
                      << std::endl;
            ASRaise(GenError(genErrGeneral));
        }

        if (!TagProcessorInitialize()) {
            std::cout << "TagProcessor could not initialize." << std::endl;
            ASRaise(GenError(genErrGeneral));
        }

        const ASUns32 version = TagProcessorGetVersion();
        std::cout << "TagProcessor " << (version >> 16) << "." << ((version >> 8) & 0xFF) << "."
                  << (version & 0xFF) << std::endl;
        std::cout << "Tagging " << csInputFileName.c_str() << " and saving as " << csOutputFileName.c_str()
                  << std::endl;

        APDFLDoc inDoc(csInputFileName.c_str(), true);
        PDDoc pdDoc = inDoc.getPDDoc();

        //=========================================================================================================================
        // 2) Set the tagging options.
        //=========================================================================================================================

        // The plugin fills this record with the confidence of the run. Set
        // recSize and zero the rest before the call.
        TagProcessorResultRec result;
        std::memset(&result, 0, sizeof(result));
        result.recSize = sizeof(result);

        ASPathName modelsPath = APDFLDoc::makePath(MODELS_DIR);
        ASPathName reportPath = APDFLDoc::makePath(DEF_REPORT);

        // Set recSize first, so that a newer plugin reads only the fields this
        // header knows. A NULL options pointer selects the defaults that are
        // set explicitly here.
        TagProcessorOptionsRec options;
        std::memset(&options, 0, sizeof(options));
        options.recSize = sizeof(options);
        options.executionProvider = kTagProcessorEPCpu; // Run the models on the CPU.
        options.runTableFormer = true;                  // Find the rows and columns of each table.
        options.classifyPictures = false;
        options.reportPath = reportPath; // Write the JSON confidence report.
        options.result = &result;        // Fill the confidence record.

        //=========================================================================================================================
        // 3) Tag the document.
        //=========================================================================================================================

        // TagProcessorAutotag changes the document in place: it adds the
        // structure tree and marks the page content. It does not save.
        const ASBool tagged = TagProcessorAutotag(pdDoc, modelsPath, &options);

        ASFileSysReleasePath(NULL, modelsPath);
        ASFileSysReleasePath(NULL, reportPath);

        if (!tagged) {
            std::cout << "TagProcessor could not tag the document." << std::endl;
            ASRaise(GenError(genErrGeneral));
        }

        ASPathName outPath = APDFLDoc::makePath(csOutputFileName.c_str());
        PDDocSave(pdDoc, PDSaveFull | PDSaveCollectGarbage, outPath, ASGetDefaultFileSys(), NULL, NULL);
        ASFileSysReleasePath(NULL, outPath);

        std::cout << "Successfully tagged the document." << std::endl;

        //=========================================================================================================================
        // 4) Report the confidence of the run.
        //=========================================================================================================================

        // The headline grade is the verdict on the whole run. The limiting
        // factor names what kept the grade from being better. The report
        // file holds the detail for each page and each element.
        std::cout << "Headline grade: " << GradeName(result.headlineGrade) << std::endl;
        std::cout << "Limited by: " << LimitingFactorName(result.limitingFactor) << std::endl;
        if (result.hasCoverageScore)
            std::cout << "Coverage score: " << result.coverageScore << std::endl;
        std::cout << "Pages: " << result.counters.nPages << ", elements: " << result.counters.nElements
                  << ", tables: " << result.counters.nTables << std::endl;
        std::cout << "Confidence report: " << DEF_REPORT << std::endl;

        // Close the plugin.
        TagProcessorTerminate();

    HANDLER

        errCode = ERRORCODE;
        lib.displayError(errCode); // If there was an error, display it.

    END_HANDLER

    return errCode; // APDFLib's destructor terminates the library.
}
