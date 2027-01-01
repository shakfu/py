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
            720.0,
            560.0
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
                        8.0,
                        500.0,
                        24.0
                    ],
                    "text": "py_ext: a Max object written in Python",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "linecount": 1,
                    "fontface": 1,
                    "fontsize": 16.0
                }
            },
            {
                "box": {
                    "id": "obj-2",
                    "maxclass": "comment",
                    "patching_rect": [
                        20.0,
                        36.0,
                        680.0,
                        20.0
                    ],
                    "text": "The script marks a class with @api.external. Messages call its methods. Double-click the object to edit the script.",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "linecount": 1
                }
            },
            {
                "box": {
                    "id": "obj-3",
                    "maxclass": "newobj",
                    "text": "py_ext scale.py",
                    "patching_rect": [
                        20.0,
                        150.0,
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
                    "id": "obj-4",
                    "maxclass": "flonum",
                    "patching_rect": [
                        20.0,
                        75.0,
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
                    "id": "obj-5",
                    "maxclass": "flonum",
                    "patching_rect": [
                        110.0,
                        75.0,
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
                    "id": "obj-6",
                    "maxclass": "flonum",
                    "patching_rect": [
                        20.0,
                        185.0,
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
                    "id": "obj-7",
                    "maxclass": "comment",
                    "patching_rect": [
                        180.0,
                        76.0,
                        400.0,
                        20.0
                    ],
                    "text": "self.inlet is 0 or 1: the right inlet sets the factor",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "linecount": 1
                }
            },
            {
                "box": {
                    "id": "obj-8",
                    "maxclass": "message",
                    "patching_rect": [
                        20.0,
                        112.0,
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
                    "id": "obj-9",
                    "maxclass": "comment",
                    "patching_rect": [
                        80.0,
                        113.0,
                        150.0,
                        20.0
                    ],
                    "text": "run the script again",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "linecount": 1
                }
            },
            {
                "box": {
                    "id": "obj-10",
                    "maxclass": "message",
                    "patching_rect": [
                        240.0,
                        112.0,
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
                    "id": "obj-11",
                    "maxclass": "comment",
                    "patching_rect": [
                        286.0,
                        113.0,
                        87.0,
                        20.0
                    ],
                    "text": "call bang()",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "linecount": 1
                }
            },
            {
                "box": {
                    "id": "obj-12",
                    "maxclass": "comment",
                    "patching_rect": [
                        180.0,
                        151.0,
                        340.0,
                        20.0
                    ],
                    "text": "the script is a .py file in the search path",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "linecount": 1
                }
            },
            {
                "box": {
                    "id": "obj-13",
                    "maxclass": "comment",
                    "patching_rect": [
                        20.0,
                        230.0,
                        600.0,
                        20.0
                    ],
                    "text": "State: [preset] calls preset(), [pattr] calls getvalue() and setvalue()",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "linecount": 1,
                    "fontface": 1
                }
            },
            {
                "box": {
                    "id": "obj-14",
                    "maxclass": "newobj",
                    "text": "py_ext counter.py",
                    "patching_rect": [
                        20.0,
                        320.0,
                        133.0,
                        22.0
                    ],
                    "numinlets": 1,
                    "numoutlets": 1,
                    "outlettype": [
                        ""
                    ],
                    "varname": "help_counter"
                }
            },
            {
                "box": {
                    "id": "obj-15",
                    "maxclass": "message",
                    "patching_rect": [
                        20.0,
                        258.0,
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
                    "id": "obj-16",
                    "maxclass": "message",
                    "patching_rect": [
                        70.0,
                        258.0,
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
                    "id": "obj-17",
                    "maxclass": "message",
                    "patching_rect": [
                        125.0,
                        258.0,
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
                    "id": "obj-18",
                    "maxclass": "comment",
                    "patching_rect": [
                        185.0,
                        259.0,
                        332.0,
                        20.0
                    ],
                    "text": "any other message calls the method of its name",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "linecount": 1
                }
            },
            {
                "box": {
                    "id": "obj-19",
                    "maxclass": "preset",
                    "patching_rect": [
                        200.0,
                        285.0,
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
                    "id": "obj-20",
                    "maxclass": "number",
                    "patching_rect": [
                        20.0,
                        350.0,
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
                    "id": "obj-21",
                    "maxclass": "comment",
                    "patching_rect": [
                        310.0,
                        295.0,
                        200.0,
                        20.0
                    ],
                    "text": "shift-click to store",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "linecount": 1
                }
            },
            {
                "box": {
                    "id": "obj-22",
                    "maxclass": "newobj",
                    "patching_rect": [
                        200.0,
                        350.0,
                        190.0,
                        22.0
                    ],
                    "text": "pattr @bindto help_counter",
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
                    "id": "obj-23",
                    "maxclass": "newobj",
                    "patching_rect": [
                        200.0,
                        380.0,
                        80.0,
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
                    "id": "obj-24",
                    "maxclass": "comment",
                    "patching_rect": [
                        20.0,
                        420.0,
                        600.0,
                        20.0
                    ],
                    "text": "@autowatch 1: a save in any editor reloads the script, while it plays",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "linecount": 1,
                    "fontface": 1
                }
            },
            {
                "box": {
                    "id": "obj-25",
                    "maxclass": "toggle",
                    "patching_rect": [
                        20.0,
                        445.0,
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
                    "id": "obj-26",
                    "maxclass": "newobj",
                    "patching_rect": [
                        60.0,
                        445.0,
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
                    "id": "obj-27",
                    "maxclass": "newobj",
                    "text": "py_ext live_edit.py @autowatch 1",
                    "patching_rect": [
                        20.0,
                        480.0,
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
                    "id": "obj-28",
                    "maxclass": "newobj",
                    "patching_rect": [
                        20.0,
                        510.0,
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
                    "id": "obj-29",
                    "maxclass": "newobj",
                    "patching_rect": [
                        160.0,
                        510.0,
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
                    "id": "obj-30",
                    "maxclass": "comment",
                    "patching_rect": [
                        260.0,
                        481.0,
                        300.0,
                        20.0
                    ],
                    "text": "More scripts: examples/py_ext",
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
                        1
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
                        "obj-6",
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
                        "obj-10",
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
                        "obj-15",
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
                        "obj-16",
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
                        "obj-17",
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
                        "obj-19",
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
                        "obj-14",
                        0
                    ],
                    "destination": [
                        "obj-20",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-22",
                        0
                    ],
                    "destination": [
                        "obj-23",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-25",
                        0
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
                        "obj-26",
                        0
                    ],
                    "destination": [
                        "obj-27",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-27",
                        0
                    ],
                    "destination": [
                        "obj-28",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-28",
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
                        "obj-28",
                        1
                    ],
                    "destination": [
                        "obj-29",
                        1
                    ]
                }
            }
        ]
    }
}