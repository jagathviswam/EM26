"""
EM26 Field Engineer Manual - PDF Exporter & Guide
=================================================
This script opens the professionally styled HTML manual in your default web browser
so you can immediately export it as a publication-ready PDF using 'Print -> Save as PDF'.
"""

import os
import sys
import webbrowser

HTML_FILE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "EM26_Field_Engineer_Manual.html")

def open_manual():
    if not os.path.exists(HTML_FILE):
        print(f"Error: HTML manual not found at {HTML_FILE}")
        return

    print("==================================================================")
    print("       EM26 Energy Meter - Field Commissioning Manual")
    print("==================================================================")
    print(f"\nOpening visual manual in your default browser:\n  {HTML_FILE}\n")
    print("How to export as a professional PDF:")
    print("  1. Press Ctrl + P (or Cmd + P on Mac).")
    print("  2. In the Destination dropdown, choose 'Save as PDF'.")
    print("  3. Set Margins to 'Default' or 'None', and ensure 'Background graphics' is CHECKED.")
    print("  4. Click 'Save' and choose your destination folder.")
    print("==================================================================\n")

    webbrowser.open(f"file:///{HTML_FILE}")

if __name__ == "__main__":
    open_manual()
