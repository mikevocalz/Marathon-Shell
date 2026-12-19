import QtQuick

// The source answered and has nothing: "No notes", "No calls". Use
// ErrorState when it did not answer; an empty list after a failed read is
// not "nothing here".
StatePlaceholder {
    objectName: "emptyState"
}
