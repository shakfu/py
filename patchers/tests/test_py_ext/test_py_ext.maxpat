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
            1230.0,
            900.0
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
                        900.0,
                        20.0
                    ],
                    "text": "[py_ext]: restart Max first, and open this patch before any [py] exists (init/py-objectmappings.txt is read at startup)",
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
                        45.0,
                        500.0,
                        20.0
                    ],
                    "text": "1. All objects load: no \"no such object\" in the console",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "linecount": 1,
                    "fontface": 1
                }
            },
            {
                "box": {
                    "id": "obj-3",
                    "maxclass": "newobj",
                    "text": "py_ext simple.py",
                    "patching_rect": [
                        20.0,
                        135.0,
                        126.0,
                        22.0
                    ],
                    "numinlets": 1,
                    "numoutlets": 2,
                    "outlettype": [
                        "",
                        ""
                    ]
                }
            },
            {
                "box": {
                    "id": "obj-4",
                    "maxclass": "message",
                    "patching_rect": [
                        20.0,
                        75.0,
                        40.0,
                        22.0
                    ],
                    "text": "bang",
                    "outlettype": [
                        ""
                    ],
                    "numinlets": 2,
                    "numoutlets": 1
                }
            },
            {
                "box": {
                    "id": "obj-5",
                    "maxclass": "message",
                    "patching_rect": [
                        70.0,
                        75.0,
                        19.0,
                        22.0
                    ],
                    "text": "5",
                    "outlettype": [
                        ""
                    ],
                    "numinlets": 2,
                    "numoutlets": 1
                }
            },
            {
                "box": {
                    "id": "obj-6",
                    "maxclass": "message",
                    "patching_rect": [
                        100.0,
                        75.0,
                        33.0,
                        22.0
                    ],
                    "text": "0.5",
                    "outlettype": [
                        ""
                    ],
                    "numinlets": 2,
                    "numoutlets": 1
                }
            },
            {
                "box": {
                    "id": "obj-7",
                    "maxclass": "message",
                    "patching_rect": [
                        145.0,
                        75.0,
                        89.0,
                        22.0
                    ],
                    "text": "set_value 7",
                    "outlettype": [
                        ""
                    ],
                    "numinlets": 2,
                    "numoutlets": 1
                }
            },
            {
                "box": {
                    "id": "obj-8",
                    "maxclass": "message",
                    "patching_rect": [
                        245.0,
                        75.0,
                        40.0,
                        22.0
                    ],
                    "text": "nope",
                    "outlettype": [
                        ""
                    ],
                    "numinlets": 2,
                    "numoutlets": 1
                }
            },
            {
                "box": {
                    "id": "obj-9",
                    "maxclass": "comment",
                    "patching_rect": [
                        20.0,
                        102.0,
                        480.0,
                        20.0
                    ],
                    "text": "bang, 5, bang: 0 5 5. 0.5: right outlet. nope: an error, \"has no method\"",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "linecount": 1
                }
            },
            {
                "box": {
                    "id": "obj-10",
                    "maxclass": "newobj",
                    "patching_rect": [
                        20.0,
                        165.0,
                        112.0,
                        22.0
                    ],
                    "text": "print simple-0",
                    "outlettype": [],
                    "numinlets": 1,
                    "numoutlets": 0
                }
            },
            {
                "box": {
                    "id": "obj-11",
                    "maxclass": "newobj",
                    "patching_rect": [
                        140.0,
                        165.0,
                        112.0,
                        22.0
                    ],
                    "text": "print simple-1",
                    "outlettype": [],
                    "numinlets": 1,
                    "numoutlets": 0
                }
            },
            {
                "box": {
                    "id": "obj-12",
                    "maxclass": "comment",
                    "patching_rect": [
                        20.0,
                        210.0,
                        500.0,
                        20.0
                    ],
                    "text": "2. self.inlet: the right inlet sets the factor, without output",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "linecount": 1,
                    "fontface": 1
                }
            },
            {
                "box": {
                    "id": "obj-13",
                    "maxclass": "flonum",
                    "patching_rect": [
                        20.0,
                        235.0,
                        60.0,
                        22.0
                    ],
                    "outlettype": [
                        "",
                        "bang"
                    ],
                    "parameter_enable": 0,
                    "numinlets": 1,
                    "numoutlets": 2
                }
            },
            {
                "box": {
                    "id": "obj-14",
                    "maxclass": "flonum",
                    "patching_rect": [
                        110.0,
                        235.0,
                        60.0,
                        22.0
                    ],
                    "outlettype": [
                        "",
                        "bang"
                    ],
                    "parameter_enable": 0,
                    "numinlets": 1,
                    "numoutlets": 2
                }
            },
            {
                "box": {
                    "id": "obj-15",
                    "maxclass": "newobj",
                    "text": "py_ext scale.py",
                    "patching_rect": [
                        20.0,
                        265.0,
                        110.0,
                        22.0
                    ],
                    "numinlets": 2,
                    "numoutlets": 1,
                    "outlettype": [
                        ""
                    ]
                }
            },
            {
                "box": {
                    "id": "obj-16",
                    "maxclass": "flonum",
                    "patching_rect": [
                        20.0,
                        295.0,
                        60.0,
                        22.0
                    ],
                    "outlettype": [
                        "",
                        "bang"
                    ],
                    "parameter_enable": 0,
                    "numinlets": 1,
                    "numoutlets": 2
                }
            },
            {
                "box": {
                    "id": "obj-17",
                    "maxclass": "comment",
                    "patching_rect": [
                        20.0,
                        340.0,
                        500.0,
                        20.0
                    ],
                    "text": "3. Reload changes the inlets and outlets: 2, 4, 1, 2, ...",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "linecount": 1,
                    "fontface": 1
                }
            },
            {
                "box": {
                    "id": "obj-18",
                    "maxclass": "newobj",
                    "text": "py_ext ext_io.py",
                    "patching_rect": [
                        20.0,
                        430.0,
                        200.0,
                        22.0
                    ],
                    "numinlets": 2,
                    "numoutlets": 2,
                    "outlettype": [
                        "",
                        ""
                    ]
                }
            },
            {
                "box": {
                    "id": "obj-19",
                    "maxclass": "message",
                    "patching_rect": [
                        20.0,
                        365.0,
                        54.0,
                        22.0
                    ],
                    "text": "reload",
                    "outlettype": [
                        ""
                    ],
                    "numinlets": 2,
                    "numoutlets": 1
                }
            },
            {
                "box": {
                    "id": "obj-20",
                    "maxclass": "comment",
                    "patching_rect": [
                        80.0,
                        366.0,
                        500.0,
                        20.0
                    ],
                    "text": "connect the new ones by hand, then reload 3 times: the left cord stays",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "linecount": 1
                }
            },
            {
                "box": {
                    "id": "obj-21",
                    "maxclass": "message",
                    "patching_rect": [
                        20.0,
                        392.0,
                        40.0,
                        22.0
                    ],
                    "text": "bang",
                    "outlettype": [
                        ""
                    ],
                    "numinlets": 2,
                    "numoutlets": 1
                }
            },
            {
                "box": {
                    "id": "obj-22",
                    "maxclass": "comment",
                    "patching_rect": [
                        66.0,
                        393.0,
                        206.0,
                        20.0
                    ],
                    "text": "each outlet sends its number",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "linecount": 1
                }
            },
            {
                "box": {
                    "id": "obj-23",
                    "maxclass": "number",
                    "patching_rect": [
                        300.0,
                        392.0,
                        60.0,
                        22.0
                    ],
                    "outlettype": [
                        "",
                        "bang"
                    ],
                    "parameter_enable": 0,
                    "numinlets": 1,
                    "numoutlets": 2
                }
            },
            {
                "box": {
                    "id": "obj-24",
                    "maxclass": "comment",
                    "patching_rect": [
                        370.0,
                        393.0,
                        200.0,
                        20.0
                    ],
                    "text": "the second inlet: \"inlet 1 n\"",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "linecount": 1
                }
            },
            {
                "box": {
                    "id": "obj-25",
                    "maxclass": "newobj",
                    "patching_rect": [
                        20.0,
                        460.0,
                        84.0,
                        22.0
                    ],
                    "text": "print io-0",
                    "outlettype": [],
                    "numinlets": 1,
                    "numoutlets": 0
                }
            },
            {
                "box": {
                    "id": "obj-26",
                    "maxclass": "newobj",
                    "patching_rect": [
                        140.0,
                        460.0,
                        84.0,
                        22.0
                    ],
                    "text": "print io-1",
                    "outlettype": [],
                    "numinlets": 1,
                    "numoutlets": 0
                }
            },
            {
                "box": {
                    "id": "obj-27",
                    "maxclass": "comment",
                    "patching_rect": [
                        20.0,
                        485.0,
                        500.0,
                        20.0
                    ],
                    "text": "Also: undo after a reload, save and reopen the patch, delete the object.",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "linecount": 1
                }
            },
            {
                "box": {
                    "id": "obj-28",
                    "maxclass": "comment",
                    "patching_rect": [
                        20.0,
                        520.0,
                        500.0,
                        20.0
                    ],
                    "text": "4. State: [preset] and [pattr]",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "linecount": 1,
                    "fontface": 1
                }
            },
            {
                "box": {
                    "id": "obj-29",
                    "maxclass": "newobj",
                    "text": "py_ext counter.py",
                    "patching_rect": [
                        20.0,
                        600.0,
                        133.0,
                        22.0
                    ],
                    "numinlets": 1,
                    "numoutlets": 1,
                    "outlettype": [
                        ""
                    ],
                    "varname": "the_counter"
                }
            },
            {
                "box": {
                    "id": "obj-30",
                    "maxclass": "message",
                    "patching_rect": [
                        20.0,
                        545.0,
                        40.0,
                        22.0
                    ],
                    "text": "bang",
                    "outlettype": [
                        ""
                    ],
                    "numinlets": 2,
                    "numoutlets": 1
                }
            },
            {
                "box": {
                    "id": "obj-31",
                    "maxclass": "message",
                    "patching_rect": [
                        70.0,
                        545.0,
                        47.0,
                        22.0
                    ],
                    "text": "reset",
                    "outlettype": [
                        ""
                    ],
                    "numinlets": 2,
                    "numoutlets": 1
                }
            },
            {
                "box": {
                    "id": "obj-32",
                    "maxclass": "message",
                    "patching_rect": [
                        125.0,
                        545.0,
                        54.0,
                        22.0
                    ],
                    "text": "set 50",
                    "outlettype": [
                        ""
                    ],
                    "numinlets": 2,
                    "numoutlets": 1
                }
            },
            {
                "box": {
                    "id": "obj-33",
                    "maxclass": "number",
                    "patching_rect": [
                        20.0,
                        630.0,
                        60.0,
                        22.0
                    ],
                    "outlettype": [
                        "",
                        "bang"
                    ],
                    "parameter_enable": 0,
                    "numinlets": 1,
                    "numoutlets": 2
                }
            },
            {
                "box": {
                    "id": "obj-34",
                    "maxclass": "preset",
                    "patching_rect": [
                        200.0,
                        545.0,
                        100.0,
                        40.0
                    ],
                    "outlettype": [
                        "preset",
                        "int",
                        "preset",
                        "int",
                        ""
                    ],
                    "numinlets": 1,
                    "numoutlets": 5
                }
            },
            {
                "box": {
                    "id": "obj-35",
                    "maxclass": "comment",
                    "patching_rect": [
                        310.0,
                        545.0,
                        260.0,
                        20.0
                    ],
                    "text": "shift-click stores, click recalls the count",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "linecount": 1
                }
            },
            {
                "box": {
                    "id": "obj-36",
                    "maxclass": "newobj",
                    "patching_rect": [
                        200.0,
                        600.0,
                        220.0,
                        22.0
                    ],
                    "text": "pattr kept @bindto the_counter",
                    "outlettype": [
                        "",
                        "",
                        ""
                    ],
                    "numinlets": 1,
                    "numoutlets": 3
                }
            },
            {
                "box": {
                    "id": "obj-37",
                    "maxclass": "message",
                    "patching_rect": [
                        310.0,
                        572.0,
                        40.0,
                        22.0
                    ],
                    "text": "bang",
                    "outlettype": [
                        ""
                    ],
                    "numinlets": 2,
                    "numoutlets": 1
                }
            },
            {
                "box": {
                    "id": "obj-38",
                    "maxclass": "comment",
                    "patching_rect": [
                        356.0,
                        573.0,
                        255.0,
                        20.0
                    ],
                    "text": "the count; also sent at each change",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "linecount": 1
                }
            },
            {
                "box": {
                    "id": "obj-39",
                    "maxclass": "newobj",
                    "patching_rect": [
                        200.0,
                        630.0,
                        91.0,
                        22.0
                    ],
                    "text": "print pattr",
                    "outlettype": [],
                    "numinlets": 1,
                    "numoutlets": 0
                }
            },
            {
                "box": {
                    "id": "obj-40",
                    "maxclass": "comment",
                    "patching_rect": [
                        20.0,
                        660.0,
                        400.0,
                        20.0
                    ],
                    "text": "Save and reopen: [pattr] restores the count.",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "linecount": 1
                }
            },
            {
                "box": {
                    "id": "obj-41",
                    "maxclass": "comment",
                    "patching_rect": [
                        580.0,
                        45.0,
                        500.0,
                        20.0
                    ],
                    "text": "5. @autowatch: edit examples/py_ext/live_edit.py while it plays",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "linecount": 1,
                    "fontface": 1
                }
            },
            {
                "box": {
                    "id": "obj-42",
                    "maxclass": "toggle",
                    "patching_rect": [
                        580.0,
                        70.0,
                        24.0,
                        24.0
                    ],
                    "outlettype": [
                        "int"
                    ],
                    "parameter_enable": 0,
                    "numinlets": 1,
                    "numoutlets": 1
                }
            },
            {
                "box": {
                    "id": "obj-43",
                    "maxclass": "newobj",
                    "patching_rect": [
                        580.0,
                        100.0,
                        77.0,
                        22.0
                    ],
                    "text": "metro 200",
                    "outlettype": [
                        ""
                    ],
                    "numinlets": 2,
                    "numoutlets": 1
                }
            },
            {
                "box": {
                    "id": "obj-44",
                    "maxclass": "newobj",
                    "text": "py_ext live_edit.py @autowatch 1",
                    "patching_rect": [
                        580.0,
                        130.0,
                        238.0,
                        22.0
                    ],
                    "numinlets": 1,
                    "numoutlets": 1,
                    "outlettype": [
                        ""
                    ]
                }
            },
            {
                "box": {
                    "id": "obj-45",
                    "maxclass": "newobj",
                    "patching_rect": [
                        580.0,
                        190.0,
                        126.0,
                        22.0
                    ],
                    "text": "makenote 100 150",
                    "outlettype": [
                        "",
                        ""
                    ],
                    "numinlets": 3,
                    "numoutlets": 2
                }
            },
            {
                "box": {
                    "id": "obj-46",
                    "maxclass": "newobj",
                    "patching_rect": [
                        580.0,
                        220.0,
                        63.0,
                        22.0
                    ],
                    "text": "noteout",
                    "outlettype": [],
                    "numinlets": 3,
                    "numoutlets": 0
                }
            },
            {
                "box": {
                    "id": "obj-47",
                    "maxclass": "comment",
                    "patching_rect": [
                        835.0,
                        90.0,
                        370.0,
                        68.0
                    ],
                    "text": "a. Change NOTES and save in another editor: it plays on.\nb. Save a syntax error: an error, and the last version plays on.\nc. Double-click: the script opens. Save reloads. Revert reads the file.\nd. Close after an edit: saved and reloaded.",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "linecount": 4
                }
            },
            {
                "box": {
                    "id": "obj-48",
                    "maxclass": "comment",
                    "patching_rect": [
                        580.0,
                        265.0,
                        500.0,
                        20.0
                    ],
                    "text": "6. Notes on time: turn on Overdrive, then drag a window about",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "linecount": 1,
                    "fontface": 1
                }
            },
            {
                "box": {
                    "id": "obj-49",
                    "maxclass": "toggle",
                    "patching_rect": [
                        580.0,
                        290.0,
                        24.0,
                        24.0
                    ],
                    "outlettype": [
                        "int"
                    ],
                    "parameter_enable": 0,
                    "numinlets": 1,
                    "numoutlets": 1
                }
            },
            {
                "box": {
                    "id": "obj-50",
                    "maxclass": "newobj",
                    "text": "py_ext step_sequencer.py",
                    "patching_rect": [
                        580.0,
                        325.0,
                        182.0,
                        22.0
                    ],
                    "numinlets": 1,
                    "numoutlets": 1,
                    "outlettype": [
                        ""
                    ]
                }
            },
            {
                "box": {
                    "id": "obj-51",
                    "maxclass": "message",
                    "patching_rect": [
                        620.0,
                        290.0,
                        75.0,
                        22.0
                    ],
                    "text": "tempo 180",
                    "outlettype": [
                        ""
                    ],
                    "numinlets": 2,
                    "numoutlets": 1
                }
            },
            {
                "box": {
                    "id": "obj-52",
                    "maxclass": "message",
                    "patching_rect": [
                        705.0,
                        290.0,
                        75.0,
                        22.0
                    ],
                    "text": "swing 0.5",
                    "outlettype": [
                        ""
                    ],
                    "numinlets": 2,
                    "numoutlets": 1
                }
            },
            {
                "box": {
                    "id": "obj-53",
                    "maxclass": "message",
                    "patching_rect": [
                        790.0,
                        290.0,
                        61.0,
                        22.0
                    ],
                    "text": "swing 0",
                    "outlettype": [
                        ""
                    ],
                    "numinlets": 2,
                    "numoutlets": 1
                }
            },
            {
                "box": {
                    "id": "obj-54",
                    "maxclass": "newobj",
                    "patching_rect": [
                        580.0,
                        355.0,
                        126.0,
                        22.0
                    ],
                    "text": "makenote 100 150",
                    "outlettype": [
                        "",
                        ""
                    ],
                    "numinlets": 3,
                    "numoutlets": 2
                }
            },
            {
                "box": {
                    "id": "obj-55",
                    "maxclass": "newobj",
                    "patching_rect": [
                        580.0,
                        385.0,
                        63.0,
                        22.0
                    ],
                    "text": "noteout",
                    "outlettype": [],
                    "numinlets": 3,
                    "numoutlets": 0
                }
            },
            {
                "box": {
                    "id": "obj-56",
                    "maxclass": "comment",
                    "patching_rect": [
                        740.0,
                        355.0,
                        340.0,
                        20.0
                    ],
                    "text": "Delete the object while it plays: it stops, no crash.",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "linecount": 1
                }
            },
            {
                "box": {
                    "id": "obj-57",
                    "maxclass": "comment",
                    "patching_rect": [
                        580.0,
                        430.0,
                        500.0,
                        20.0
                    ],
                    "text": "7. From the scheduler thread, with Overdrive",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "linecount": 1,
                    "fontface": 1
                }
            },
            {
                "box": {
                    "id": "obj-58",
                    "maxclass": "toggle",
                    "patching_rect": [
                        580.0,
                        455.0,
                        24.0,
                        24.0
                    ],
                    "outlettype": [
                        "int"
                    ],
                    "parameter_enable": 0,
                    "numinlets": 1,
                    "numoutlets": 1
                }
            },
            {
                "box": {
                    "id": "obj-59",
                    "maxclass": "newobj",
                    "patching_rect": [
                        580.0,
                        485.0,
                        77.0,
                        22.0
                    ],
                    "text": "metro 100",
                    "outlettype": [
                        ""
                    ],
                    "numinlets": 2,
                    "numoutlets": 1
                }
            },
            {
                "box": {
                    "id": "obj-60",
                    "maxclass": "newobj",
                    "text": "py_ext euclidean.py",
                    "patching_rect": [
                        580.0,
                        515.0,
                        147.0,
                        22.0
                    ],
                    "numinlets": 1,
                    "numoutlets": 1,
                    "outlettype": [
                        ""
                    ]
                }
            },
            {
                "box": {
                    "id": "obj-61",
                    "maxclass": "message",
                    "patching_rect": [
                        620.0,
                        455.0,
                        89.0,
                        22.0
                    ],
                    "text": "pattern 5 8",
                    "outlettype": [
                        ""
                    ],
                    "numinlets": 2,
                    "numoutlets": 1
                }
            },
            {
                "box": {
                    "id": "obj-62",
                    "maxclass": "message",
                    "patching_rect": [
                        720.0,
                        455.0,
                        54.0,
                        22.0
                    ],
                    "text": "reload",
                    "outlettype": [
                        ""
                    ],
                    "numinlets": 2,
                    "numoutlets": 1
                }
            },
            {
                "box": {
                    "id": "obj-63",
                    "maxclass": "button",
                    "patching_rect": [
                        580.0,
                        545.0,
                        24.0,
                        24.0
                    ],
                    "numinlets": 1,
                    "numoutlets": 1
                }
            },
            {
                "box": {
                    "id": "obj-64",
                    "maxclass": "comment",
                    "patching_rect": [
                        580.0,
                        595.0,
                        500.0,
                        20.0
                    ],
                    "text": "8. Time limit and a missing script",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "linecount": 1,
                    "fontface": 1
                }
            },
            {
                "box": {
                    "id": "obj-65",
                    "maxclass": "newobj",
                    "text": "py_ext missing_script.py",
                    "patching_rect": [
                        580.0,
                        650.0,
                        182.0,
                        22.0
                    ],
                    "numinlets": 1,
                    "numoutlets": 1,
                    "outlettype": [
                        ""
                    ]
                }
            },
            {
                "box": {
                    "id": "obj-66",
                    "maxclass": "message",
                    "patching_rect": [
                        580.0,
                        622.0,
                        54.0,
                        22.0
                    ],
                    "text": "reload",
                    "outlettype": [
                        ""
                    ],
                    "numinlets": 2,
                    "numoutlets": 1
                }
            },
            {
                "box": {
                    "id": "obj-67",
                    "maxclass": "comment",
                    "patching_rect": [
                        640.0,
                        623.0,
                        290.0,
                        20.0
                    ],
                    "text": "\"script not found\", and the object stays",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "linecount": 1
                }
            },
            {
                "box": {
                    "id": "obj-68",
                    "maxclass": "comment",
                    "patching_rect": [
                        580.0,
                        700.0,
                        500.0,
                        20.0
                    ],
                    "text": "9. With [py]: delete and undo each object, then quit Max",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "linecount": 1,
                    "fontface": 1
                }
            },
            {
                "box": {
                    "id": "obj-69",
                    "maxclass": "newobj",
                    "patching_rect": [
                        580.0,
                        755.0,
                        110.0,
                        22.0
                    ],
                    "text": "py",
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
                    "id": "obj-70",
                    "maxclass": "message",
                    "patching_rect": [
                        580.0,
                        727.0,
                        103.0,
                        22.0
                    ],
                    "text": "eval __name__",
                    "outlettype": [
                        ""
                    ],
                    "numinlets": 2,
                    "numoutlets": 1
                }
            },
            {
                "box": {
                    "id": "obj-71",
                    "maxclass": "comment",
                    "patching_rect": [
                        689.0,
                        728.0,
                        241.0,
                        20.0
                    ],
                    "text": "__main__, if it is the first [py]",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "linecount": 1
                }
            },
            {
                "box": {
                    "id": "obj-72",
                    "maxclass": "newobj",
                    "patching_rect": [
                        580.0,
                        785.0,
                        70.0,
                        22.0
                    ],
                    "text": "print py",
                    "outlettype": [],
                    "numinlets": 1,
                    "numoutlets": 0
                }
            }
        ],
        "lines": [
            {
                "patchline": {
                    "source": [
                        "obj-4",
                        0
                    ],
                    "destination": [
                        "obj-3",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-5",
                        0
                    ],
                    "destination": [
                        "obj-3",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-6",
                        0
                    ],
                    "destination": [
                        "obj-3",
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
                        "obj-3",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-8",
                        0
                    ],
                    "destination": [
                        "obj-3",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-3",
                        0
                    ],
                    "destination": [
                        "obj-10",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-3",
                        1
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
                        "obj-13",
                        0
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
                        "obj-14",
                        0
                    ],
                    "destination": [
                        "obj-15",
                        1
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-15",
                        0
                    ],
                    "destination": [
                        "obj-16",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-19",
                        0
                    ],
                    "destination": [
                        "obj-18",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-21",
                        0
                    ],
                    "destination": [
                        "obj-18",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-23",
                        0
                    ],
                    "destination": [
                        "obj-18",
                        1
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-18",
                        0
                    ],
                    "destination": [
                        "obj-25",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-18",
                        1
                    ],
                    "destination": [
                        "obj-26",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-30",
                        0
                    ],
                    "destination": [
                        "obj-29",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-31",
                        0
                    ],
                    "destination": [
                        "obj-29",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-32",
                        0
                    ],
                    "destination": [
                        "obj-29",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-29",
                        0
                    ],
                    "destination": [
                        "obj-33",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-34",
                        0
                    ],
                    "destination": [
                        "obj-29",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-37",
                        0
                    ],
                    "destination": [
                        "obj-36",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-36",
                        0
                    ],
                    "destination": [
                        "obj-39",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-42",
                        0
                    ],
                    "destination": [
                        "obj-43",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-43",
                        0
                    ],
                    "destination": [
                        "obj-44",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-44",
                        0
                    ],
                    "destination": [
                        "obj-45",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-45",
                        0
                    ],
                    "destination": [
                        "obj-46",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-45",
                        1
                    ],
                    "destination": [
                        "obj-46",
                        1
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-49",
                        0
                    ],
                    "destination": [
                        "obj-50",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-51",
                        0
                    ],
                    "destination": [
                        "obj-50",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-52",
                        0
                    ],
                    "destination": [
                        "obj-50",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-53",
                        0
                    ],
                    "destination": [
                        "obj-50",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-50",
                        0
                    ],
                    "destination": [
                        "obj-54",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-54",
                        0
                    ],
                    "destination": [
                        "obj-55",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-54",
                        1
                    ],
                    "destination": [
                        "obj-55",
                        1
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-58",
                        0
                    ],
                    "destination": [
                        "obj-59",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-59",
                        0
                    ],
                    "destination": [
                        "obj-60",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-61",
                        0
                    ],
                    "destination": [
                        "obj-60",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-62",
                        0
                    ],
                    "destination": [
                        "obj-60",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-60",
                        0
                    ],
                    "destination": [
                        "obj-63",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-66",
                        0
                    ],
                    "destination": [
                        "obj-65",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-70",
                        0
                    ],
                    "destination": [
                        "obj-69",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-69",
                        0
                    ],
                    "destination": [
                        "obj-72",
                        0
                    ]
                }
            }
        ]
    }
}