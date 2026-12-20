# File                 : qthelp_generator.py
# Project              : Cantor
# Description          : see README for more description
# --------------------------------------------------------------------
# SPDX-FileCopyrightText: 2023 Alexander Semke <alexander.semke@web.de>
# SPDX-License-Identifier: GPL-2.0-or-later

import os
import re
from bs4 import BeautifulSoup

files = os.listdir('.')

index = open('./maxima_377.html', 'r')
qhp = open('./help.qhp', 'w')
qhcp = open('./help.qhcp', 'w')

html = index.read()
soup = BeautifulSoup(html, features='html.parser')

title = soup.find('title').text

#######################################
#code for generation of QtHelp files##
######################################

# populate qhp file with headers and table of contents
qhp.writelines("""<?xml version="1.0" encoding="UTF-8"?>
<QtHelpProject version="1.0">
    <namespace>org.kde.maxima.5.46</namespace>l

    <virtualFolder>doc</virtualFolder>

    <customFilter name="Maxima">
        <filterAttribute>Maxima Documentation</filterAttribute>
        <filterAttribute>Maxima 5.46</filterAttribute>
    </customFilter>

    <filterSection>
        <toc>
            <section title="Maxima Documentation 5.46" ref="maxima_0.html">

                <section title="Maxima Infrastructure" ref="maxima.html#SEC1">
                    <section title="Introduction to Maxima" ref="maxima.html#Introduction-to-Maxima"></section>
                    <section title="Bug Detection and Reporting" ref="maxima_1.html#Bug-Detection-and-Reporting"></section>
                    <section title="Help" ref="maxima_3.html#Help"></section>
                    <section title="Command Line" ref="maxima_6.html#Command-Line"></section>
                    <section title="Data Types and Structures" ref="maxima_10.html#Data-Types-and-Structures"></section>
                    <section title="Expressions" ref="maxima_28.html#Expressions"></section>
                    <section title="Operators" ref="maxima_34.html#Operators"></section>
                    <section title="Evaluation" ref="maxima_42.html#Evaluation"></section>
                    <section title="Simplification" ref="maxima_44.html#Simplification"></section>
                    <section title="Mathematical Functions" ref="maxima_47.html#Mathematical-Functions"></section>
                    <section title="Maximas Database" ref="maxima_56.html#Maxima_0027s-Database"></section>
                    <section title="Plotting" ref="maxima_61.html#Plotting"></section>
                    <section title="File Input and Output" ref="maxima_68.html#File-Input-and-Output"></section>
                </section>


                <section title="Support for specific areas of mathematics" ref="maxima_0.html">
                    <section title="Polynomials" ref="maxima_74.html#Polynomials"></section>
                    <section title="Special Functions" ref="maxima_77.html#Special-Functions"></section>
                    <section title="Elliptic Functions" ref="maxima_88.html#Elliptic-Functions"></section>
                    <section title="Limits" ref="maxima_92.html#Limits"></section>
                    <section title="Differentiation" ref="maxima_94.html#Differentiation"></section>
                    <section title="Integration" ref="maxima_96.html#Integration"></section>
                    <section title="Equations" ref="maxima_101.html#Equations"></section>
                    <section title="Differential Equations" ref="maxima_103.html#Differential-Equations"></section>
                    <section title="Numerical" ref="maxima_106.html#Numerical"></section>
                    <section title="Matrices and Linear Algebra" ref="maxima_113.html#Matrices-and-Linear-Algebra"></section>
                    <section title="Affine" ref="maxima_120.html#Affine"></section>
                    <section title="itensor" ref="maxima_123.html#itensor"></section>
                    <section title="ctensor" ref="maxima_126.html#ctensor"></section>
                    <section title="atensor" ref="maxima_129.html#atensor"></section>
                    <section title="Sums, Products and Series" ref="maxima_132.html#Sums-Products-and-Series"></section>
                    <section title="Number Theory" ref="maxima_139.html#Number-Theory"></section>
                    <section title="Symmetries" ref="maxima_141.html#Symmetries"></section>
                    <section title="Groups" ref="maxima_144.html#Groups"></section>
                </section>


                <section title="Advanced facilities and programming" ref="maxima_0.html">
                    <section title="Runtime Environment" ref="maxima_146.html#Runtime-Environment"></section>
                    <section title="Miscellaneous Options" ref="maxima_150.html#Miscellaneous-Options"></section>
                    <section title="Rules and Patterns" ref="maxima_154.html#Rules-and-Patterns"></section>
                    <section title="Sets" ref="maxima_157.html#Sets"></section>
                    <section title="Function Definition" ref="maxima_160.html#Function-Definition"></section>
                    <section title="Program Flow" ref="maxima_165.html#Program-Flow"></section>
                    <section title="Debugging" ref="maxima_170.html#Debugging"></section>
                </section>


                <section title="Additional packages" ref="maxima_0.html">
                    <section title="alt-display" ref="maxima_174.html#alt_002ddisplay_002dpkg"></section>
                    <section title="asympa" ref="maxima_177.html#asympa_002dpkg"></section>
                    <section title="augmented_lagrangian" ref="maxima_180.html#augmented_005flagrangian_002dpkg"></section>
                    <section title="Bernstein" ref="maxima_182.html#Bernstein_002dpkg"></section>
                    <section title="bitwise" ref="maxima_184.html#bitwise_002dpkg"></section>
                    <section title="bode" ref="maxima_186.html#bode_002dpkg"></section>
                    <section title="celine" ref="maxima_188.html#celine_002dpkg"></section>
                    <section title="clebsch_gordan" ref="maxima_190.html#clebsch_005fgordan_002dpkg"></section>
                    <section title="cobyla" ref="maxima_192.html#cobyla_002dpkg"></section>
                    <section title="combinatorics" ref="maxima_196.html#combinatorics_002dpkg"></section>
                    <section title="contrib_ode" ref="maxima_199.html#contrib_005fode_002dpkg"></section>
                    <section title="desciptive" ref="maxima_205.html#descriptive_002dpkg"></section>
                    <section title="diag" ref="maxima_210.html#diag_002dpkg"></section>
                    <section title="distrib" ref="maxima_212.html#distrib_002dpkg"></section>
                    <section title="draw" ref="maxima_216.html#draw_002dpkg"></section>
                    <section title="drawdf" ref="maxima_221.html#drawdf_002dpkg"></section>
                    <section title="dynamics" ref="maxima_224.html#dynamics_002dpkg"></section>
                    <section title="engineering-format" ref="maxima_228.html#engineering_002dformat_002dpkg"></section>
                    <section title="ezunits" ref="maxima_230.html#ezunits_002dpkg"></section>
                    <section title="f90" ref="maxima_234.html#f90_002dpkg"></section>
                    <section title="finance" ref="maxima_236.html#finance_002dpkg"></section>
                    <section title="fractals" ref="maxima_239.html#fractals_002dpkg"></section>
                    <section title="gentran" ref="maxima_245.html#gentran_002dpkg"></section>
                    <section title="ggf" ref="maxima_251.html#ggf_002dpkg"></section>
                    <section title="graphs" ref="maxima_253.html#graphs_002dpkg"></section>
                    <section title="grobner" ref="maxima_256.html#grobner_002dpkg"></section>
                    <section title="hompack" ref="maxima_259.html#hompack_002dpkg"></section>
                    <section title="impdiff" ref="maxima_262.html#impdiff_002dpkg"></section>
                    <section title="interpol" ref="maxima_264.html#interpol_002dpkg"></section>
                    <section title="lapack" ref="maxima_267.html#lapack_002dpkg"></section>
                    <section title="lbfgs" ref="maxima_270.html#lbfgs_002dpkg"></section>
                    <section title="lindstedt" ref="maxima_273.html#lindstedt_002dpkg"></section>
                    <section title="linearalgebra" ref="maxima_275.html#linearalgebra_002dpkg"></section>
                    <section title="lsquares" ref="maxima_278.html#lsquares_002dpkg"></section>
                    <section title="makeOrders" ref="maxima_284.html#makeOrders_002dpkg"></section>
                    <section title="minpack" ref="maxima_281.html#minpack_002dpkg"></section>
                    <section title="mnewton" ref="maxima_286.html#mnewton_002dpkg"></section>
                    <section title="numericalio" ref="maxima_289.html#numericalio_002dpkg"></section>
                    <section title="odepack" ref="maxima_293.html#odepack_002dpkg"></section>
                    <section title="operatingsystem" ref="maxima_297.html#operatingsystem_002dpkg"></section>
                    <section title="opsubst" ref="maxima_302.html#opsubst_002dpkg"></section>
                    <section title="orthopoly" ref="maxima_304.html#orthopoly_002dpkg"></section>
                    <section title="pytranslate" ref="maxima_307.html#pytranslate"></section>
                    <section title="quantum-computing" ref="maxima_311.html#quantum_005fcomputing_002dpkg"></section>
                    <section title="ratpow" ref="maxima_314.html#ratpow_002dpkg"></section>
                    <section title="romberg" ref="maxima_316.html#romberg_002dpkg"></section>
                    <section title="simplex" ref="maxima_318.html#simplex_002dpkg"></section>
                    <section title="simplification" ref="maxima_321.html#simplification_002dpkg"></section>
                    <section title="solve_rec" ref="maxima_329.html#solve_005frec_002dpkg"></section>
                    <section title="stats" ref="maxima_332.html#stats_002dpkg"></section>
                    <section title="stirling" ref="maxima_337.html#stirling_002dpkg"></section>
                    <section title="stringproc" ref="maxima_339.html#stringproc_002dpkg"></section>
                    <section title="to_poly_solve" ref="maxima_345.html#to_005fpoly_005fsolve_002dpkg"></section>
                    <section title="unit" ref="maxima_347.html#unit_002dpkg"></section>
                    <section title="wrstcse" ref="maxima_350.html#wrstcse_002dpkg"></section>
                    <section title="zeilberger" ref="maxima_335.html#zeilberger_002dpkg"></section>
                </section>


                <section title="Understanding maxima's output" ref="maxima_0.html">
                    <section title="Error and Warning Messages" ref="maxima_344.html#Error-and-warning-messages5"></section>
                </section>

                <section title="Appendix A: Function and Variable Index" ref="maxima_377.html#Function-and-Variable-Index"></section>
                <section title="Appendix B: Documentation Categories" ref="maxima_378.html#Documentation-Categories"></section>
            </section>
        </toc>\n
        <keywords>""")

# read all the keywords from maxima_363.html and write them to qhp under <keywords> section
for i in soup.find_all('code'):
    keyword = i.text.replace("<", "")
    keyword = re.sub(r" ?\([^)]+\)", "", keyword)
    ref = i.find_parent('a')

    qhp.write('<keyword name = "{}" ref = "{}"/>\n'.format(keyword, ref['href']))

# write the tail
qhp.writelines("""</keywords>
            <files>
            <file>*.html</file>
            <file>figures/*.gif</file>
            <file>figures/*.png</file>
        </files>
    </filterSection>

</QtHelpProject> """)

# populate qhcp filein
qhcp.writelines("""<?xml version="1.0" encoding="utf-8" ?>
            <QHelpCollectionProject version="1.0">

                <docFiles>
                    <generate>
                        <file>
                            <input>help.qhp</input>
                            <output>help.qch</output>
                        </file>
                    </generate>

                    <register>
                        <file>help.qch</file>
                    </register>
                </docFiles>

            </QHelpCollectionProject>""")

##############################################################
#qhp, qhcp input files are generate, now generate output files
#############################################################

stream = os.popen('qhelpgenerator-qt5 help.qhcp -o help.qhc')

index.close()
qhp.close()
qhcp.close()
