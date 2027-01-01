{
    "patcher": {
        "fileversion": 1,
        "appversion": {
            "major": 8,
            "minor": 5,
            "revision": 3,
            "architecture": "x64",
            "modernui": 1
        },
        "classnamespace": "box",
        "rect": [
            100.0,
            100.0,
            780.0,
            400.0
        ],
        "default_fontsize": 12.0,
        "default_fontface": 0,
        "default_fontname": "Arial",
        "gridsize": [
            15.0,
            15.0
        ],
        "boxes": [
            {
                "box": {
                    "id": "obj-1",
                    "maxclass": "comment",
                    "patching_rect": [
                        20.0,
                        10.0,
                        600.0,
                        20.0
                    ],
                    "text": "Double-click: the py_code editor",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "linecount": 1,
                    "fontface": 1
                }
            },
            {
                "box": {
                    "id": "obj-2",
                    "maxclass": "comment",
                    "patching_rect": [
                        20.0,
                        32.0,
                        740.0,
                        20.0
                    ],
                    "text": "Double-click each py. A window with Python colours and buttons opens. If Max's plain text editor opens, py_code is missing.",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "linecount": 1
                }
            },
            {
                "box": {
                    "id": "obj-3",
                    "maxclass": "comment",
                    "patching_rect": [
                        20.0,
                        70.0,
                        200.0,
                        20.0
                    ],
                    "text": "With a file",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "linecount": 1,
                    "fontface": 1
                }
            },
            {
                "box": {
                    "id": "obj-4",
                    "maxclass": "newobj",
                    "patching_rect": [
                        20.0,
                        95.0,
                        350.0,
                        22.0
                    ],
                    "text": "py @name edit_file @file test_editor.py @run_on_close 0",
                    "outlettype": [
                        "",
                        "bang",
                        "bang"
                    ],
                    "numinlets": 1,
                    "numoutlets": 3
                }
            },
            {
                "box": {
                    "id": "obj-5",
                    "maxclass": "comment",
                    "patching_rect": [
                        20.0,
                        122.0,
                        420.0,
                        84.0
                    ],
                    "text": "Save: greyed until you edit; then writes examples/tests/test_editor.py\nRevert: reads the file again\nRun: the console shows \"test_editor.py ran\"\nShift-Return on the last line: \"hello from the editor\" comes out\nCmd-S saves. Closing asks nothing and runs nothing.",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "linecount": 5
                }
            },
            {
                "box": {
                    "id": "obj-6",
                    "maxclass": "comment",
                    "patching_rect": [
                        460.0,
                        70.0,
                        200.0,
                        20.0
                    ],
                    "text": "Without a file",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "linecount": 1,
                    "fontface": 1
                }
            },
            {
                "box": {
                    "id": "obj-7",
                    "maxclass": "newobj",
                    "patching_rect": [
                        460.0,
                        95.0,
                        140.0,
                        22.0
                    ],
                    "text": "py @name edit_none",
                    "outlettype": [
                        "",
                        "bang",
                        "bang"
                    ],
                    "numinlets": 1,
                    "numoutlets": 3
                }
            },
            {
                "box": {
                    "id": "obj-8",
                    "maxclass": "comment",
                    "patching_rect": [
                        460.0,
                        122.0,
                        310.0,
                        68.0
                    ],
                    "text": "Type x = 1, then close: it runs (right outlet bangs)\nReopen: the text is kept\nSave As: then the title is the file's name\nLoad: another file; the patch is then unsaved",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "linecount": 4
                }
            },
            {
                "box": {
                    "id": "obj-9",
                    "maxclass": "message",
                    "patching_rect": [
                        460.0,
                        215.0,
                        54.0,
                        22.0
                    ],
                    "text": "eval x",
                    "outlettype": [
                        ""
                    ],
                    "numinlets": 2,
                    "numoutlets": 1
                }
            },
            {
                "box": {
                    "id": "obj-10",
                    "maxclass": "comment",
                    "patching_rect": [
                        520.0,
                        216.0,
                        129.0,
                        20.0
                    ],
                    "text": "1 after the close",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "linecount": 1
                }
            },
            {
                "box": {
                    "id": "obj-11",
                    "maxclass": "newobj",
                    "patching_rect": [
                        20.0,
                        290.0,
                        98.0,
                        22.0
                    ],
                    "text": "print file-out",
                    "outlettype": [],
                    "numinlets": 1,
                    "numoutlets": 0
                }
            },
            {
                "box": {
                    "id": "obj-12",
                    "maxclass": "newobj",
                    "patching_rect": [
                        125.0,
                        290.0,
                        98.0,
                        22.0
                    ],
                    "text": "print file-error",
                    "outlettype": [],
                    "numinlets": 1,
                    "numoutlets": 0
                }
            },
            {
                "box": {
                    "id": "obj-13",
                    "maxclass": "newobj",
                    "patching_rect": [
                        230.0,
                        290.0,
                        98.0,
                        22.0
                    ],
                    "text": "print file-ok",
                    "outlettype": [],
                    "numinlets": 1,
                    "numoutlets": 0
                }
            },
            {
                "box": {
                    "id": "obj-14",
                    "maxclass": "newobj",
                    "patching_rect": [
                        460.0,
                        290.0,
                        98.0,
                        22.0
                    ],
                    "text": "print none-out",
                    "outlettype": [],
                    "numinlets": 1,
                    "numoutlets": 0
                }
            },
            {
                "box": {
                    "id": "obj-15",
                    "maxclass": "newobj",
                    "patching_rect": [
                        565.0,
                        290.0,
                        98.0,
                        22.0
                    ],
                    "text": "print none-error",
                    "outlettype": [],
                    "numinlets": 1,
                    "numoutlets": 0
                }
            },
            {
                "box": {
                    "id": "obj-16",
                    "maxclass": "newobj",
                    "patching_rect": [
                        670.0,
                        290.0,
                        98.0,
                        22.0
                    ],
                    "text": "print none-ok",
                    "outlettype": [],
                    "numinlets": 1,
                    "numoutlets": 0
                }
            },
            {
                "box": {
                    "id": "obj-17",
                    "maxclass": "comment",
                    "patching_rect": [
                        20.0,
                        330.0,
                        640.0,
                        20.0
                    ],
                    "text": "Also delete a py while its window is open: the window closes, with a warning if it has unsaved edits.",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "linecount": 1
                }
            }
        ],
        "lines": [
            {
                "patchline": {
                    "source": [
                        "obj-9",
                        0
                    ],
                    "destination": [
                        "obj-7",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-4",
                        0
                    ],
                    "destination": [
                        "obj-11",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-4",
                        1
                    ],
                    "destination": [
                        "obj-12",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-4",
                        2
                    ],
                    "destination": [
                        "obj-13",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-7",
                        0
                    ],
                    "destination": [
                        "obj-14",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-7",
                        1
                    ],
                    "destination": [
                        "obj-15",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-7",
                        2
                    ],
                    "destination": [
                        "obj-16",
                        0
                    ]
                }
            }
        ]
    }
}