cmake_minimum_required(VERSION 3.18)
get_filename_component(output "${CMAKE_CURRENT_LIST_DIR}/../build" ABSOLUTE)
file(MAKE_DIRECTORY "${output}")

function(fetch name url hash)
    file(DOWNLOAD "${url}" "${output}/${name}" EXPECTED_HASH "SHA256=${hash}" TLS_VERIFY ON SHOW_PROGRESS)
    if(name MATCHES "[.]zip$")
        file(ARCHIVE_EXTRACT INPUT "${output}/${name}" DESTINATION "${output}")
    endif()
endfunction()

fetch(blargg.zip "https://codeload.github.com/retrio/gb-test-roms/zip/refs/heads/master"
    CF874113A853E2A752508C94355CA2EE4E78830C128753CE8DF60B7A760C00AF)
set(moon mts-20260714-0944-31510e1)
fetch(mooneye.zip "https://gekkio.fi/files/mooneye-test-suite/${moon}/${moon}.zip"
    18AA29462DFE1FCD32A2CB3621733ABDC72410074918B9245AA99A6920F7D3F2)
fetch(dmg-acid2.gb "https://github.com/mattcurrie/dmg-acid2/releases/download/v1.0/dmg-acid2.gb"
    464E14B7D42E7FEEA0B7EDE42BE7071DC88913F75B9FFA444299424B63D1DFF1)
fetch(reference-dmg.png "https://raw.githubusercontent.com/mattcurrie/dmg-acid2/master/img/reference-dmg.png"
    CA966D50895C7EFEF05838590D148C2CBFD7FBA57DAB986F25B35B4DA71ABB57)
if(WIN32 AND WITH_SDL)
    fetch(SDL2.zip "https://www.libsdl.org/release/SDL2-devel-2.32.10-VC.zip"
        AF347939395A58B365846AAEA27391E69F9EC9D4DD650D6AC40802159B418A6E)
endif()

fetch(mealy.zip "https://codeload.github.com/mattcurrie/mealybug-tearoom-tests/zip/refs/heads/master"
    765E4C9C29FAA7F5A0C238E8AF69FDC33ACD25494B9D99181C1176997553D4D9)
set(mealy "${output}/mealybug-tearoom-tests-master")
file(ARCHIVE_EXTRACT INPUT "${mealy}/mealybug-tearoom-tests.zip" DESTINATION "${mealy}")
