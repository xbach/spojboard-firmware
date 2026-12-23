#include "UpdateRequest.h"

#include <string.h>

bool isMultipartUpload(const char* contentType)
{
    static const char PREFIX[] = "multipart/";
    return contentType && strncmp(contentType, PREFIX, sizeof(PREFIX) - 1) == 0;
}

UploadOutcome uploadOutcome(const char* contentType, bool installed, const char* error)
{
    if (!isMultipartUpload(contentType))
        return UploadOutcome::NoFile;
    if (error && *error)
        return UploadOutcome::Failed;
    return installed ? UploadOutcome::Installed : UploadOutcome::NoFile;
}

bool UploadState::takes(bool fileStart)
{
    if (fileStart)
        file = file == File::None ? File::First : File::Later;
    return file == File::First;
}

bool updateCheckDue(bool fromOwnPage, bool haveResult, uint32_t ageMs)
{
    return fromOwnPage || !haveResult || ageMs >= UPDATE_CHECK_INTERVAL_MS;
}
